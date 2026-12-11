#include "PluginProcessor.h"
#include "PluginEditor.h"

SolarChopAudioProcessor::SolarChopAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    formatManager.registerBasicFormats();
    chopAudio = std::make_shared<solarchop::AudioData>();
    syncSourceAudio = std::make_shared<solarchop::AudioData>();
    syncProcessedAudio = std::make_shared<solarchop::AudioData>();
}

SolarChopAudioProcessor::~SolarChopAudioProcessor()
{
    workerPool.removeAllJobs(true, 3000);
}

void SolarChopAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& v : voices)
        v.active = false;
}

void SolarChopAudioProcessor::releaseResources()
{
}

bool SolarChopAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SolarChopAudioProcessor::setManualBPM(double bpm)
{
    double clamped = juce::jlimit(40.0, 300.0, bpm);
    manualBpm.store(clamped);
    if (!followDawBpm.load())
        projectBpm.store(clamped);
}

void SolarChopAudioProcessor::togglePlayback(int activeTab)
{
    if (transportPlaying.load() && transportTab.load() == activeTab)
    {
        stopPlayback();
        return;
    }

    transportTab.store(activeTab);
    transportPos.store(0.0);
    transportPlaying.store(true);
}

void SolarChopAudioProcessor::stopPlayback()
{
    transportPlaying.store(false);
    transportPos.store(0.0);
    const juce::ScopedLock sl(dataLock);
    for (auto& v : voices)
        v.active = false;
}

double SolarChopAudioProcessor::getPlayheadNormalized(int tabIndex) const
{
    const juce::ScopedLock sl(dataLock);
    if (tabIndex == 0)
    {
        if (!chopAudio || chopAudio->isEmpty()) return 0.0;
        if (transportPlaying.load() && transportTab.load() == 0)
            return juce::jlimit(0.0, 1.0, transportPos.load() / static_cast<double>(chopAudio->getNumSamples()));

        for (const auto& v : voices)
        {
            if (v.active)
                return juce::jlimit(0.0, 1.0, v.readPos / static_cast<double>(chopAudio->getNumSamples()));
        }
        return 0.0;
    }
    else
    {
        auto activeBuf = (auditionOriginal.load() || !syncProcessedAudio || syncProcessedAudio->isEmpty())
                             ? syncSourceAudio
                             : syncProcessedAudio;
        if (!activeBuf || activeBuf->isEmpty()) return 0.0;
        if (transportPlaying.load() && transportTab.load() == 1)
            return juce::jlimit(0.0, 1.0, transportPos.load() / static_cast<double>(activeBuf->getNumSamples()));
        return 0.0;
    }
}

void SolarChopAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // Update DAW host BPM if connected
    if (followDawBpm.load())
    {
        if (auto* ph = getPlayHead())
        {
            if (auto posInfo = ph->getPosition())
            {
                if (auto bpmOpt = posInfo->getBpm())
                {
                    if (*bpmOpt >= 30.0 && *bpmOpt <= 300.0)
                        projectBpm.store(*bpmOpt);
                }
            }
        }
    }
    else
    {
        projectBpm.store(manualBpm.load());
    }

    const int numSamples = buffer.getNumSamples();
    const int numOutCh = buffer.getNumChannels();

    const juce::ScopedTryLock sl(dataLock);
    if (!sl.isLocked())
        return;

    // Handle MIDI note triggers for Tab 1 slices (C1 = MIDI 36 upward)
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn() && chopAudio && !chopAudio->isEmpty())
        {
            int sliceIdx = msg.getNoteNumber() - 36;
            if (sliceIdx >= 0 && sliceIdx < static_cast<int>(chopSlices.size()))
            {
                if (chokeEnabled.load())
                {
                    for (auto& v : voices)
                        v.active = false;
                }

                for (auto& v : voices)
                {
                    if (!v.active)
                    {
                        const auto& s = chopSlices[static_cast<size_t>(sliceIdx)];
                        v.active = true;
                        v.sliceIndex = sliceIdx;
                        v.readPos = static_cast<double>(s.startSample);
                        v.endSample = s.endSample;
                        v.gain = msg.getFloatVelocity();
                        v.fadeSamples = 0;
                        lastTriggeredSlice.store(sliceIdx);
                        break;
                    }
                }
            }
        }
    }

    // Render active Tab 1 slice voices
    if (chopAudio && !chopAudio->isEmpty())
    {
        const double ratio = chopAudio->sampleRate / hostSampleRate;
        const int srcChCount = chopAudio->getNumChannels();
        const int totalSrc = chopAudio->getNumSamples();
        const int fadeLen = std::max(16, static_cast<int>(hostSampleRate * 0.004));

        for (auto& v : voices)
        {
            if (!v.active) continue;

            for (int i = 0; i < numSamples; ++i)
            {
                int idx0 = static_cast<int>(v.readPos);
                if (idx0 >= v.endSample || idx0 >= totalSrc - 1)
                {
                    v.active = false;
                    break;
                }

                float frac = static_cast<float>(v.readPos - static_cast<double>(idx0));
                int idx1 = std::min(idx0 + 1, totalSrc - 1);

                // Smooth click-free envelope at slice edges
                float env = 1.0f;
                if (v.fadeSamples < fadeLen)
                    env = static_cast<float>(v.fadeSamples) / static_cast<float>(fadeLen);
                int remain = v.endSample - idx0;
                if (remain < fadeLen)
                    env = std::min(env, static_cast<float>(remain) / static_cast<float>(fadeLen));

                float g = v.gain * env;
                for (int ch = 0; ch < numOutCh; ++ch)
                {
                    const auto& src = chopAudio->channels[static_cast<size_t>(ch % srcChCount)];
                    float sample = src[static_cast<size_t>(idx0)] * (1.0f - frac)
                                 + src[static_cast<size_t>(idx1)] * frac;
                    buffer.addSample(ch, i, sample * g);
                }

                v.readPos += ratio;
                v.fadeSamples++;
            }
        }
    }

    // Render full transport playback (Tab 1 or Tab 2)
    if (transportPlaying.load())
    {
        std::shared_ptr<const solarchop::AudioData> playBuf;
        bool shouldLoop = false;

        if (transportTab.load() == 0)
        {
            playBuf = chopAudio;
            shouldLoop = true;
        }
        else
        {
            playBuf = (auditionOriginal.load() || !syncProcessedAudio || syncProcessedAudio->isEmpty())
                          ? syncSourceAudio
                          : syncProcessedAudio;
            shouldLoop = syncLooping.load();
        }

        if (playBuf && !playBuf->isEmpty())
        {
            const double ratio = playBuf->sampleRate / hostSampleRate;
            const int srcChCount = playBuf->getNumChannels();
            const int totalSrc = playBuf->getNumSamples();
            double pos = transportPos.load();

            for (int i = 0; i < numSamples; ++i)
            {
                if (pos >= static_cast<double>(totalSrc - 1))
                {
                    if (shouldLoop)
                        pos = 0.0;
                    else
                    {
                        transportPlaying.store(false);
                        pos = 0.0;
                        break;
                    }
                }

                int idx0 = static_cast<int>(pos);
                int idx1 = std::min(idx0 + 1, totalSrc - 1);
                float frac = static_cast<float>(pos - static_cast<double>(idx0));

                for (int ch = 0; ch < numOutCh; ++ch)
                {
                    const auto& src = playBuf->channels[static_cast<size_t>(ch % srcChCount)];
                    float sample = src[static_cast<size_t>(idx0)] * (1.0f - frac)
                                 + src[static_cast<size_t>(idx1)] * frac;
                    buffer.addSample(ch, i, sample);
                }
                pos += ratio;
            }
            transportPos.store(pos);
        }
        else
        {
            transportPlaying.store(false);
        }
    }
}

bool SolarChopAudioProcessor::decodeAudioFile(const juce::File& file, solarchop::AudioData& dest)
{
    if (!file.existsAsFile())
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader || reader->lengthInSamples <= 0)
        return false;

    // Limit to 5 minutes at 48kHz to protect plugin memory
    const int numSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000LL * 300LL));
    const int numChannels = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));

    juce::AudioBuffer<float> tempBuf(numChannels, numSamples);
    reader->read(&tempBuf, 0, numSamples, 0, true, numChannels > 1);

    dest.sampleRate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
    dest.channels.assign(static_cast<size_t>(numChannels), std::vector<float>(static_cast<size_t>(numSamples)));
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* src = tempBuf.getReadPointer(ch);
        std::copy(src, src + numSamples, dest.channels[static_cast<size_t>(ch)].begin());
    }
    return true;
}

bool SolarChopAudioProcessor::loadChopAudioFile(const juce::File& file)
{
    auto newAudio = std::make_shared<solarchop::AudioData>();
    if (!decodeAudioFile(file, *newAudio))
        return false;

    auto analysis = solarchop::analyzeBeatsAndChop(
        *newAudio, chopSensitivity, minSliceMs, beatGridMode, snapZeroCross, 32);

    {
        const juce::ScopedLock sl(dataLock);
        stopPlayback();
        chopAudio = newAudio;
        chopSlices = std::move(analysis.slices);
        chopDetectedBPM = analysis.estimatedBPM;
        chopFileName = file.getFileNameWithoutExtension();
        selectedSliceIndex = 0;
        lastTriggeredSlice.store(-1);
    }

    uiStateVersion.fetch_add(1);
    return true;
}

void SolarChopAudioProcessor::clearChopAudio()
{
    const juce::ScopedLock sl(dataLock);
    stopPlayback();
    chopAudio = std::make_shared<solarchop::AudioData>();
    chopSlices.clear();
    chopFileName.clear();
    chopDetectedBPM = 120.0;
    selectedSliceIndex = 0;
    lastTriggeredSlice.store(-1);
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::reanalyzeChops()
{
    std::shared_ptr<solarchop::AudioData> audioCopy;
    {
        const juce::ScopedLock sl(dataLock);
        audioCopy = chopAudio;
    }
    if (!audioCopy || audioCopy->isEmpty())
        return;

    auto analysis = solarchop::analyzeBeatsAndChop(
        *audioCopy, chopSensitivity, minSliceMs, beatGridMode, snapZeroCross, 32);

    {
        const juce::ScopedLock sl(dataLock);
        chopSlices = std::move(analysis.slices);
        chopDetectedBPM = analysis.estimatedBPM;
        selectedSliceIndex = juce::jlimit(0, std::max(0, static_cast<int>(chopSlices.size()) - 1), selectedSliceIndex);
    }
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::addManualSlice(int samplePos)
{
    const juce::ScopedLock sl(dataLock);
    if (!chopAudio || chopAudio->isEmpty()) return;

    const int n = chopAudio->getNumSamples();
    samplePos = juce::jlimit(64, std::max(64, n - 64), samplePos);

    if (snapZeroCross)
    {
        auto mono = solarchop::makeMonoMix(*chopAudio);
        samplePos = solarchop::snapToZeroCrossing(mono, samplePos);
    }

    std::vector<int> starts;
    starts.reserve(chopSlices.size() + 1);
    for (const auto& s : chopSlices)
        starts.push_back(s.startSample);
    if (starts.empty()) starts.push_back(0);
    starts.push_back(samplePos);

    std::sort(starts.begin(), starts.end());
    starts.erase(std::unique(starts.begin(), starts.end(), [](int a, int b) { return std::abs(a - b) < 128; }), starts.end());

    chopSlices.clear();
    for (size_t i = 0; i < starts.size(); ++i)
    {
        solarchop::ChopSlice cs;
        cs.startSample = starts[i];
        cs.endSample = (i + 1 < starts.size()) ? starts[i + 1] : n;
        cs.midiNote = 36 + static_cast<int>(i);
        chopSlices.push_back(cs);
    }
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::moveSlice(int sliceIndex, int newSamplePos)
{
    const juce::ScopedLock sl(dataLock);
    if (sliceIndex <= 0 || sliceIndex >= static_cast<int>(chopSlices.size()) || !chopAudio)
        return;

    int minPos = chopSlices[static_cast<size_t>(sliceIndex - 1)].startSample + 128;
    int maxPos = (sliceIndex + 1 < static_cast<int>(chopSlices.size()))
                     ? chopSlices[static_cast<size_t>(sliceIndex + 1)].startSample - 128
                     : chopAudio->getNumSamples() - 128;

    if (minPos >= maxPos) return;
    newSamplePos = juce::jlimit(minPos, maxPos, newSamplePos);

    chopSlices[static_cast<size_t>(sliceIndex)].startSample = newSamplePos;
    chopSlices[static_cast<size_t>(sliceIndex - 1)].endSample = newSamplePos;
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::removeSlice(int sliceIndex)
{
    const juce::ScopedLock sl(dataLock);
    if (sliceIndex <= 0 || sliceIndex >= static_cast<int>(chopSlices.size()))
        return;

    int nextEnd = chopSlices[static_cast<size_t>(sliceIndex)].endSample;
    chopSlices[static_cast<size_t>(sliceIndex - 1)].endSample = nextEnd;
    chopSlices.erase(chopSlices.begin() + sliceIndex);

    for (size_t i = 0; i < chopSlices.size(); ++i)
        chopSlices[i].midiNote = 36 + static_cast<int>(i);

    selectedSliceIndex = juce::jlimit(0, std::max(0, static_cast<int>(chopSlices.size()) - 1), selectedSliceIndex);
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::triggerSlice(int sliceIndex, float velocity)
{
    const juce::ScopedLock sl(dataLock);
    if (!chopAudio || chopAudio->isEmpty() || sliceIndex < 0 || sliceIndex >= static_cast<int>(chopSlices.size()))
        return;

    selectedSliceIndex = sliceIndex;

    if (chokeEnabled.load())
    {
        for (auto& v : voices)
            v.active = false;
    }

    for (auto& v : voices)
    {
        if (!v.active)
        {
            const auto& s = chopSlices[static_cast<size_t>(sliceIndex)];
            v.active = true;
            v.sliceIndex = sliceIndex;
            v.readPos = static_cast<double>(s.startSample);
            v.endSample = s.endSample;
            v.gain = juce::jlimit(0.1f, 1.0f, velocity);
            v.fadeSamples = 0;
            lastTriggeredSlice.store(sliceIndex);
            break;
        }
    }
}

std::shared_ptr<const solarchop::AudioData> SolarChopAudioProcessor::getChopAudio() const
{
    const juce::ScopedLock sl(dataLock);
    return chopAudio;
}

std::vector<solarchop::ChopSlice> SolarChopAudioProcessor::getChopSlices() const
{
    const juce::ScopedLock sl(dataLock);
    return chopSlices;
}

juce::File SolarChopAudioProcessor::getExportDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("SolarChop_DAW_Exports");
    dir.createDirectory();
    return dir;
}

bool SolarChopAudioProcessor::writeAudioDataToWav(const solarchop::AudioData& audio, const juce::File& destFile)
{
    if (audio.isEmpty()) return false;

    destFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> outStream(destFile.createOutputStream());
    if (!outStream) return false;

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(outStream.get(), audio.sampleRate,
                                  static_cast<unsigned int>(audio.getNumChannels()), 24, {}, 0));
    if (!writer) return false;

    outStream.release(); // writer now owns stream

    const int numCh = audio.getNumChannels();
    const int numSamples = audio.getNumSamples();
    juce::AudioBuffer<float> buf(numCh, numSamples);
    for (int ch = 0; ch < numCh; ++ch)
        std::copy(audio.channels[static_cast<size_t>(ch)].begin(),
                  audio.channels[static_cast<size_t>(ch)].end(),
                  buf.getWritePointer(ch));

    return writer->writeFromAudioSampleBuffer(buf, 0, numSamples);
}

juce::File SolarChopAudioProcessor::exportSliceToWav(int sliceIndex)
{
    solarchop::AudioData sliceAudio;
    juce::String baseName;

    {
        const juce::ScopedLock sl(dataLock);
        if (!chopAudio || chopAudio->isEmpty() || sliceIndex < 0 || sliceIndex >= static_cast<int>(chopSlices.size()))
            return {};

        const auto& s = chopSlices[static_cast<size_t>(sliceIndex)];
        int len = std::max(0, s.endSample - s.startSample);
        if (len < 16) return {};

        sliceAudio.sampleRate = chopAudio->sampleRate;
        sliceAudio.channels.resize(static_cast<size_t>(chopAudio->getNumChannels()));
        for (int ch = 0; ch < chopAudio->getNumChannels(); ++ch)
        {
            const auto& src = chopAudio->channels[static_cast<size_t>(ch)];
            sliceAudio.channels[static_cast<size_t>(ch)].assign(src.begin() + s.startSample, src.begin() + s.endSample);
        }
        baseName = chopFileName.isEmpty() ? "Sample" : chopFileName;
    }

    auto safeBase = juce::File::createLegalFileName(baseName);
    auto dest = getExportDirectory().getChildFile(
        "SolarChop_" + safeBase + "_Chop" + juce::String(sliceIndex + 1).paddedLeft('0', 2) + ".wav");

    return writeAudioDataToWav(sliceAudio, dest) ? dest : juce::File{};
}

juce::StringArray SolarChopAudioProcessor::exportAllSlicesToWav()
{
    juce::StringArray files;
    int count = 0;
    {
        const juce::ScopedLock sl(dataLock);
        count = static_cast<int>(chopSlices.size());
    }
    for (int i = 0; i < count; ++i)
    {
        auto f = exportSliceToWav(i);
        if (f.existsAsFile())
            files.add(f.getFullPathName());
    }
    return files;
}

// ============================================================================
// Tab 2: Tempo Sync (1-Click) & Scale Changer
// ============================================================================
bool SolarChopAudioProcessor::loadSyncAudioFile(const juce::File& file)
{
    auto newAudio = std::make_shared<solarchop::AudioData>();
    if (!decodeAudioFile(file, *newAudio))
        return false;

    auto beatAnalysis = solarchop::analyzeBeatsAndChop(*newAudio, 0.6f, 140.0f, solarchop::BeatGridMode::AutoBeats, true, 16);
    auto keyEst = solarchop::detectKeyAndScale(*newAudio);

    {
        const juce::ScopedLock sl(dataLock);
        stopPlayback();
        syncSourceAudio = newAudio;
        syncProcessedAudio = newAudio;
        syncFileName = file.getFileNameWithoutExtension();
        syncDetectedBPM = beatAnalysis.estimatedBPM;
        syncDetectedKey = keyEst;

        syncParams.sourceBPM = beatAnalysis.estimatedBPM;
        syncParams.targetBPM = projectBpm.load();
        syncParams.sourceRoot = keyEst.rootNote;
        syncParams.targetRoot = keyEst.rootNote;
        syncParams.targetScale = keyEst.isMinor ? solarchop::ScaleType::NaturalMinor : solarchop::ScaleType::Major;
        hasProcessedSyncResult.store(false);
    }

    uiStateVersion.fetch_add(1);
    return true;
}

void SolarChopAudioProcessor::copyTab1ToTab2()
{
    std::shared_ptr<solarchop::AudioData> srcCopy;
    juce::String nameCopy;
    double bpmCopy = 120.0;

    {
        const juce::ScopedLock sl(dataLock);
        if (!chopAudio || chopAudio->isEmpty()) return;
        srcCopy = chopAudio;
        nameCopy = chopFileName;
        bpmCopy = chopDetectedBPM;
    }

    auto keyEst = solarchop::detectKeyAndScale(*srcCopy);

    {
        const juce::ScopedLock sl(dataLock);
        stopPlayback();
        syncSourceAudio = srcCopy;
        syncProcessedAudio = srcCopy;
        syncFileName = nameCopy;
        syncDetectedBPM = bpmCopy;
        syncDetectedKey = keyEst;

        syncParams.sourceBPM = bpmCopy;
        syncParams.targetBPM = projectBpm.load();
        syncParams.sourceRoot = keyEst.rootNote;
        syncParams.targetRoot = keyEst.rootNote;
        syncParams.targetScale = keyEst.isMinor ? solarchop::ScaleType::NaturalMinor : solarchop::ScaleType::Major;
        hasProcessedSyncResult.store(false);
    }

    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::clearSyncAudio()
{
    const juce::ScopedLock sl(dataLock);
    stopPlayback();
    syncSourceAudio = std::make_shared<solarchop::AudioData>();
    syncProcessedAudio = std::make_shared<solarchop::AudioData>();
    syncFileName.clear();
    syncDetectedBPM = 120.0;
    syncDetectedKey = {};
    hasProcessedSyncResult.store(false);
    uiStateVersion.fetch_add(1);
}

void SolarChopAudioProcessor::setSyncParams(const solarchop::TempoScaleParams& p)
{
    const juce::ScopedLock sl(dataLock);
    syncParams = p;
}

solarchop::TempoScaleParams SolarChopAudioProcessor::getSyncParams() const
{
    const juce::ScopedLock sl(dataLock);
    return syncParams;
}

void SolarChopAudioProcessor::applyTempoAndScaleAsync()
{
    std::shared_ptr<solarchop::AudioData> srcCopy;
    solarchop::TempoScaleParams paramsCopy;

    {
        const juce::ScopedLock sl(dataLock);
        if (!syncSourceAudio || syncSourceAudio->isEmpty())
            return;
        srcCopy = syncSourceAudio;
        syncParams.targetBPM = projectBpm.load();
        paramsCopy = syncParams;
    }

    syncProcessing.store(true);
    uiStateVersion.fetch_add(1);

    workerPool.addJob([this, srcCopy, paramsCopy]()
    {
        auto processed = std::make_shared<solarchop::AudioData>(
            solarchop::processTempoAndScale(*srcCopy, paramsCopy));

        {
            const juce::ScopedLock sl(dataLock);
            syncProcessedAudio = processed;
            hasProcessedSyncResult.store(true);
            auditionOriginal.store(false);
            transportPos.store(0.0);
        }

        syncProcessing.store(false);
        uiStateVersion.fetch_add(1);
    });
}

std::shared_ptr<const solarchop::AudioData> SolarChopAudioProcessor::getSyncDisplayAudio() const
{
    const juce::ScopedLock sl(dataLock);
    if (auditionOriginal.load() || !syncProcessedAudio || syncProcessedAudio->isEmpty())
        return syncSourceAudio;
    return syncProcessedAudio;
}

juce::File SolarChopAudioProcessor::exportSyncedAudioToWav(const juce::File& explicitDest)
{
    std::shared_ptr<const solarchop::AudioData> outAudio;
    juce::String baseName;
    solarchop::TempoScaleParams p;

    {
        const juce::ScopedLock sl(dataLock);
        outAudio = (syncProcessedAudio && !syncProcessedAudio->isEmpty()) ? syncProcessedAudio : syncSourceAudio;
        baseName = syncFileName.isEmpty() ? "Sample" : syncFileName;
        p = syncParams;
    }

    if (!outAudio || outAudio->isEmpty())
        return {};

    juce::File dest = explicitDest;
    if (dest == juce::File{})
    {
        const auto& noteNames = solarchop::getNoteNames();
        juce::String rootStr = noteNames[static_cast<size_t>(juce::jlimit(0, 11, p.targetRoot))];
        juce::String scaleStr = solarchop::getScaleDefinition(p.targetScale).name;
        scaleStr = scaleStr.upToFirstOccurrenceOf(" ", false, false);

        int bpmInt = static_cast<int>(std::round(projectBpm.load() * p.speedMultiplier));
        auto safeBase = juce::File::createLegalFileName(baseName);
        auto safeRoot = rootStr.replace("#", "sharp");

        dest = getExportDirectory().getChildFile(
            "SolarChop_" + safeBase + "_" + juce::String(bpmInt) + "bpm_" + safeRoot + "_" + scaleStr + ".wav");
    }

    return writeAudioDataToWav(*outAudio, dest) ? dest : juce::File{};
}

void SolarChopAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::ValueTree state("SolarChopState");
    state.setProperty("manualBpm", manualBpm.load(), nullptr);
    state.setProperty("followDawBpm", followDawBpm.load(), nullptr);
    state.setProperty("chopSensitivity", chopSensitivity, nullptr);
    state.setProperty("minSliceMs", minSliceMs, nullptr);
    state.setProperty("beatGridMode", static_cast<int>(beatGridMode), nullptr);
    state.setProperty("snapZeroCross", snapZeroCross, nullptr);
    state.setProperty("chokeEnabled", chokeEnabled.load(), nullptr);

    juce::MemoryOutputStream mos(destData, true);
    state.writeToStream(mos);
}

void SolarChopAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData(data, static_cast<size_t>(sizeInBytes));
    if (state.isValid() && state.hasType("SolarChopState"))
    {
        setManualBPM(state.getProperty("manualBpm", 120.0));
        followDawBpm.store(state.getProperty("followDawBpm", true));
        chopSensitivity = state.getProperty("chopSensitivity", 0.65f);
        minSliceMs = state.getProperty("minSliceMs", 140.0f);
        beatGridMode = static_cast<solarchop::BeatGridMode>(static_cast<int>(state.getProperty("beatGridMode", 0)));
        snapZeroCross = state.getProperty("snapZeroCross", true);
        chokeEnabled.store(state.getProperty("chokeEnabled", true));
    }
}

juce::AudioProcessorEditor* SolarChopAudioProcessor::createEditor()
{
    return new SolarChopAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SolarChopAudioProcessor();
}
