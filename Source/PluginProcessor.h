#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SolarChopDSP.h"
#include <atomic>
#include <memory>
#include <vector>

class SolarChopAudioProcessor : public juce::AudioProcessor
{
public:
    SolarChopAudioProcessor();
    ~SolarChopAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SolarChop"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // --- Transport & Project Tempo ---
    double getProjectBPM() const { return projectBpm.load(); }
    void setManualBPM(double bpm);
    bool isFollowingDawBpm() const { return followDawBpm.load(); }
    void setFollowDawBpm(bool shouldFollow) { followDawBpm.store(shouldFollow); }

    void togglePlayback(int activeTab);
    void stopPlayback();
    bool isPlaying() const { return transportPlaying.load(); }
    double getPlayheadNormalized(int tabIndex) const;

    // --- Tab 1: Beat Chopper ---
    bool loadChopAudioFile(const juce::File& file);
    void clearChopAudio();
    void reanalyzeChops();
    void addManualSlice(int samplePos);
    void moveSlice(int sliceIndex, int newSamplePos);
    void removeSlice(int sliceIndex);
    void triggerSlice(int sliceIndex, float velocity = 1.0f);

    void setChopSensitivity(float s) { chopSensitivity = juce::jlimit(0.0f, 1.0f, s); }
    float getChopSensitivity() const { return chopSensitivity; }
    void setMinSliceMs(float ms) { minSliceMs = juce::jlimit(40.0f, 1000.0f, ms); }
    float getMinSliceMs() const { return minSliceMs; }
    void setBeatGridMode(solarchop::BeatGridMode m) { beatGridMode = m; }
    solarchop::BeatGridMode getBeatGridMode() const { return beatGridMode; }
    void setSnapZeroCross(bool snap) { snapZeroCross = snap; }
    bool getSnapZeroCross() const { return snapZeroCross; }
    void setChokeEnabled(bool choke) { chokeEnabled.store(choke); }
    bool isChokeEnabled() const { return chokeEnabled.load(); }
    void setSelectedSlice(int idx) { selectedSliceIndex = idx; }
    int getSelectedSlice() const { return selectedSliceIndex; }

    double getChopDetectedBPM() const { return chopDetectedBPM; }
    juce::String getChopFileName() const { return chopFileName; }
    std::shared_ptr<const solarchop::AudioData> getChopAudio() const;
    std::vector<solarchop::ChopSlice> getChopSlices() const;
    int getLastTriggeredSlice() const { return lastTriggeredSlice.load(); }

    juce::File exportSliceToWav(int sliceIndex);
    juce::StringArray exportAllSlicesToWav();

    // --- Tab 2: Tempo Sync & Scale ---
    bool loadSyncAudioFile(const juce::File& file);
    void copyTab1ToTab2();
    void clearSyncAudio();
    void applyTempoAndScaleAsync();

    void setSyncParams(const solarchop::TempoScaleParams& p);
    solarchop::TempoScaleParams getSyncParams() const;
    void setAuditionOriginal(bool orig) { auditionOriginal.store(orig); }
    bool isAuditioningOriginal() const { return auditionOriginal.load(); }
    void setSyncLooping(bool loop) { syncLooping.store(loop); }
    bool isSyncLooping() const { return syncLooping.load(); }

    bool isSyncProcessing() const { return syncProcessing.load(); }
    uint32_t getUiStateVersion() const { return uiStateVersion.load(); }
    juce::String getSyncFileName() const { return syncFileName; }
    solarchop::KeyEstimate getSyncDetectedKey() const { return syncDetectedKey; }
    double getSyncDetectedBPM() const { return syncDetectedBPM; }
    bool hasSyncedResult() const { return hasProcessedSyncResult.load(); }
    std::shared_ptr<const solarchop::AudioData> getSyncDisplayAudio() const;
    juce::File exportSyncedAudioToWav(const juce::File& explicitDest = {});

private:
    struct SliceVoice
    {
        bool active = false;
        int sliceIndex = -1;
        double readPos = 0.0;
        int endSample = 0;
        float gain = 1.0f;
        int fadeSamples = 0;
    };

    bool decodeAudioFile(const juce::File& file, solarchop::AudioData& dest);
    static bool writeAudioDataToWav(const solarchop::AudioData& audio, const juce::File& destFile);
    static juce::File getExportDirectory();

    juce::AudioFormatManager formatManager;
    mutable juce::CriticalSection dataLock;

    double hostSampleRate = 44100.0;
    std::atomic<double> projectBpm { 120.0 };
    std::atomic<double> manualBpm { 120.0 };
    std::atomic<bool> followDawBpm { true };

    // Transport state
    std::atomic<bool> transportPlaying { false };
    std::atomic<int> transportTab { 0 }; // 0 = Tab1 full playback, 1 = Tab2 playback
    std::atomic<double> transportPos { 0.0 };

    // Tab 1 state
    std::shared_ptr<solarchop::AudioData> chopAudio;
    std::vector<solarchop::ChopSlice> chopSlices;
    juce::String chopFileName;
    double chopDetectedBPM = 120.0;
    float chopSensitivity = 0.65f;
    float minSliceMs = 140.0f;
    solarchop::BeatGridMode beatGridMode = solarchop::BeatGridMode::AutoBeats;
    bool snapZeroCross = true;
    int selectedSliceIndex = 0;
    std::atomic<bool> chokeEnabled { true };
    std::atomic<int> lastTriggeredSlice { -1 };
    std::array<SliceVoice, 16> voices;

    // Tab 2 state
    std::shared_ptr<solarchop::AudioData> syncSourceAudio;
    std::shared_ptr<solarchop::AudioData> syncProcessedAudio;
    juce::String syncFileName;
    double syncDetectedBPM = 120.0;
    solarchop::KeyEstimate syncDetectedKey;
    solarchop::TempoScaleParams syncParams;
    std::atomic<bool> auditionOriginal { false };
    std::atomic<bool> syncLooping { true };
    std::atomic<bool> syncProcessing { false };
    std::atomic<bool> hasProcessedSyncResult { false };
    std::atomic<uint32_t> uiStateVersion { 0 };

    juce::ThreadPool workerPool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SolarChopAudioProcessor)
};
