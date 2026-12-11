#include "PluginEditor.h"

namespace
{
bool isSupportedAudioExtension(const juce::String& path)
{
    auto ext = juce::File(path).getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff"
        || ext == ".mp3" || ext == ".flac" || ext == ".ogg";
}

void drawWaveformPath(juce::Graphics& g,
                      const solarchop::AudioData& audio,
                      juce::Rectangle<float> area,
                      juce::Colour waveColour)
{
    if (audio.isEmpty() || area.getWidth() < 4.0f || area.getHeight() < 4.0f)
        return;

    const int numSamples = audio.getNumSamples();
    const int numCh = audio.getNumChannels();
    const int pixelW = static_cast<int>(area.getWidth());
    const float midY = area.getCentreY();
    const float halfH = area.getHeight() * 0.44f;

    juce::Path upper, lower;
    upper.preallocateSpace(pixelW * 2);
    lower.preallocateSpace(pixelW * 2);

    const double samplesPerPixel = static_cast<double>(numSamples) / static_cast<double>(std::max(1, pixelW));

    for (int px = 0; px < pixelW; ++px)
    {
        int s0 = static_cast<int>(px * samplesPerPixel);
        int s1 = std::min(numSamples, std::max(s0 + 1, static_cast<int>((px + 1) * samplesPerPixel)));
        int step = std::max(1, (s1 - s0) / 32);

        float minV = 0.0f, maxV = 0.0f;
        for (int s = s0; s < s1; s += step)
        {
            float v = audio.channels[0][static_cast<size_t>(s)];
            if (numCh > 1)
                v = 0.5f * (v + audio.channels[1][static_cast<size_t>(s)]);
            minV = std::min(minV, v);
            maxV = std::max(maxV, v);
        }

        float x = area.getX() + static_cast<float>(px);
        float yTop = midY - maxV * halfH;
        float yBot = midY - minV * halfH;

        if (px == 0)
        {
            upper.startNewSubPath(x, yTop);
            lower.startNewSubPath(x, yBot);
        }
        else
        {
            upper.lineTo(x, yTop);
            lower.lineTo(x, yBot);
        }
    }

    // Center zero line
    g.setColour(solarchop_ui::Colors::oledGrid);
    g.drawHorizontalLine(static_cast<int>(midY), area.getX(), area.getRight());

    // Glow pass
    g.setColour(waveColour.withAlpha(0.22f));
    g.strokePath(upper, juce::PathStrokeType(3.0f));
    g.strokePath(lower, juce::PathStrokeType(3.0f));

    // Crisp waveform outline
    g.setColour(waveColour);
    g.strokePath(upper, juce::PathStrokeType(1.3f));
    g.strokePath(lower, juce::PathStrokeType(1.3f));
}
} // namespace

// ============================================================================
// DragToDawHandle
// ============================================================================
DragToDawHandle::DragToDawHandle(const juce::String& labelText,
                                 std::function<juce::StringArray()> fileProviderFn)
    : text(labelText), provideFiles(std::move(fileProviderFn))
{
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

void DragToDawHandle::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced(1.5f);
    juce::Colour topCol = hovered ? solarchop_ui::Colors::solarGlow : solarchop_ui::Colors::solarAmber;
    juce::Colour botCol = hovered ? solarchop_ui::Colors::copperAccent : solarchop_ui::Colors::copperDeep;

    g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(hovered ? 0.36f : 0.20f));
    g.fillRoundedRectangle(r.expanded(2.0f), 8.0f);

    juce::ColourGradient grad(topCol, r.getTopLeft(), botCol, r.getBottomLeft(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, 6.5f);

    g.setColour(juce::Colours::white.withAlpha(0.4f));
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);

    // Grip dots on left
    g.setColour(solarchop_ui::Colors::chassisRim.withAlpha(0.7f));
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(r.getX() + 10.0f + col * 5.0f, r.getCentreY() - 6.0f + row * 5.0f, 2.6f, 2.6f);

    g.setColour(solarchop_ui::Colors::chassisRim);
    g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
    auto label = statusHint.isNotEmpty() ? statusHint : text;
    g.drawFittedText(label, getLocalBounds().reduced(24, 2), juce::Justification::centred, 1);
}

void DragToDawHandle::mouseDown(const juce::MouseEvent&)
{
    dragTriggered = false;
    statusHint.clear();
    repaint();
}

void DragToDawHandle::mouseDrag(const juce::MouseEvent& e)
{
    if (dragTriggered || e.getDistanceFromDragStart() < 4)
        return;

    dragTriggered = true;
    auto files = provideFiles ? provideFiles() : juce::StringArray{};
    if (files.isEmpty())
    {
        statusHint = "LOAD AUDIO FIRST";
        repaint();
        return;
    }

    juce::DragAndDropContainer::performExternalDragDropOfFiles(files, false, this);
}

void DragToDawHandle::mouseUp(const juce::MouseEvent&)
{
    dragTriggered = false;
}

// ============================================================================
// ChopWaveformComponent (Tab 1)
// ============================================================================
ChopWaveformComponent::ChopWaveformComponent(SolarChopAudioProcessor& proc)
    : processor(proc)
{
}

bool ChopWaveformComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isSupportedAudioExtension(f))
            return true;
    return false;
}

void ChopWaveformComponent::filesDropped(const juce::StringArray& files, int, int)
{
    fileHover = false;
    for (const auto& path : files)
    {
        if (isSupportedAudioExtension(path))
        {
            if (processor.loadChopAudioFile(juce::File(path)))
            {
                if (onFileLoaded) onFileLoaded();
                break;
            }
        }
    }
    repaint();
}

int ChopWaveformComponent::xToSample(int x, int totalSamples) const
{
    auto inner = getLocalBounds().reduced(10, 26);
    float norm = juce::jlimit(0.0f, 1.0f, static_cast<float>(x - inner.getX()) / static_cast<float>(std::max(1, inner.getWidth())));
    return static_cast<int>(norm * static_cast<float>(totalSamples));
}

float ChopWaveformComponent::sampleToX(int sample, int totalSamples) const
{
    auto inner = getLocalBounds().reduced(10, 26);
    float norm = totalSamples > 0 ? static_cast<float>(sample) / static_cast<float>(totalSamples) : 0.0f;
    return static_cast<float>(inner.getX()) + norm * static_cast<float>(inner.getWidth());
}

int ChopWaveformComponent::findMarkerNearX(int x, int totalSamples) const
{
    auto slices = processor.getChopSlices();
    for (int i = 1; i < static_cast<int>(slices.size()); ++i)
    {
        float mx = sampleToX(slices[static_cast<size_t>(i)].startSample, totalSamples);
        if (std::abs(mx - static_cast<float>(x)) <= 7.0f)
            return i;
    }
    return -1;
}

void ChopWaveformComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    solarchop_ui::SolarHardwareLookAndFeel::drawRecessedOled(g, bounds, 9.0f);

    if (fileHover)
    {
        g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(0.18f));
        g.fillRoundedRectangle(bounds.reduced(2.0f), 8.0f);
        g.setColour(solarchop_ui::Colors::solarGlow);
        g.drawRoundedRectangle(bounds.reduced(2.0f), 8.0f, 2.0f);
    }

    auto audio = processor.getChopAudio();
    if (!audio || audio->isEmpty())
    {
        g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(0.85f));
        g.setFont(juce::Font(juce::FontOptions(16.0f).withStyle("Bold")));
        g.drawText("DROP ANY AUDIO FILE HERE TO AUTO-CHOP BY BEATS",
                   bounds.reduced(16.0f).translated(0.0f, -10.0f),
                   juce::Justification::centred);

        g.setColour(solarchop_ui::Colors::oledSubText);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText("Supports WAV, MP3, AIFF, FLAC, OGG  |  Click slices to audition  |  Double-click to add chop  |  Drag markers to fine-tune",
                   bounds.reduced(16.0f).translated(0.0f, 14.0f),
                   juce::Justification::centred);
        return;
    }

    auto slices = processor.getChopSlices();
    const int totalSamples = audio->getNumSamples();
    auto waveArea = bounds.reduced(10.0f, 26.0f);

    // Top OLED telemetry strip
    g.setColour(solarchop_ui::Colors::oledText);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    juce::String info = processor.getChopFileName()
                      + "   |   DETECTED: " + juce::String(processor.getChopDetectedBPM(), 1) + " BPM"
                      + "   |   " + juce::String(slices.size()) + " CHOPS"
                      + "   |   " + juce::String(audio->getDurationSeconds(), 2) + "s";
    g.drawText(info, bounds.reduced(12.0f, 4.0f).removeFromTop(18.0f), juce::Justification::centredLeft);

    // Draw slice background tinting
    int selectedIdx = processor.getSelectedSlice();
    int activeIdx = processor.getLastTriggeredSlice();
    for (int i = 0; i < static_cast<int>(slices.size()); ++i)
    {
        float x0 = sampleToX(slices[static_cast<size_t>(i)].startSample, totalSamples);
        float x1 = sampleToX(slices[static_cast<size_t>(i)].endSample, totalSamples);
        juce::Rectangle<float> sliceRect(x0, waveArea.getY(), std::max(1.0f, x1 - x0), waveArea.getHeight());

        if (i == selectedIdx)
        {
            g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(0.18f));
            g.fillRect(sliceRect);
        }
        else if (i % 2 == 1)
        {
            g.setColour(juce::Colours::white.withAlpha(0.03f));
            g.fillRect(sliceRect);
        }

        if (i == activeIdx && processor.getPlayheadNormalized(0) > 0.0)
        {
            g.setColour(solarchop_ui::Colors::solarGlow.withAlpha(0.10f));
            g.fillRect(sliceRect);
        }
    }

    // Draw waveform
    drawWaveformPath(g, *audio, waveArea, solarchop_ui::Colors::solarAmber);

    // Draw chop slice markers and numbered tags
    for (int i = 0; i < static_cast<int>(slices.size()); ++i)
    {
        float mx = sampleToX(slices[static_cast<size_t>(i)].startSample, totalSamples);
        bool isSelected = (i == selectedIdx);

        g.setColour(isSelected ? solarchop_ui::Colors::solarGlow : solarchop_ui::Colors::copperAccent.withAlpha(0.9f));
        g.drawLine(mx, waveArea.getY(), mx, waveArea.getBottom(), isSelected ? 2.0f : 1.25f);

        juce::Rectangle<float> tagRect(mx + 2.0f, waveArea.getY() + 2.0f, 20.0f, 15.0f);
        g.setColour(isSelected ? solarchop_ui::Colors::solarAmber : solarchop_ui::Colors::oledBgAlt.withAlpha(0.9f));
        g.fillRoundedRectangle(tagRect, 3.0f);
        g.setColour(isSelected ? solarchop_ui::Colors::chassisRim : solarchop_ui::Colors::solarGlow);
        g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
        g.drawText(juce::String(i + 1), tagRect, juce::Justification::centred);
    }

    // Playhead cursor
    double ph = processor.getPlayheadNormalized(0);
    if (ph > 0.0)
    {
        float px = waveArea.getX() + static_cast<float>(ph) * waveArea.getWidth();
        g.setColour(solarchop_ui::Colors::emeraldLed);
        g.drawLine(px, waveArea.getY(), px, waveArea.getBottom(), 2.0f);
    }

    // Bottom hint bar
    g.setColour(solarchop_ui::Colors::oledSubText);
    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    g.drawText("Click: Audition Chop   |   Drag Line: Adjust Chop   |   Double-Click: Add Chop   |   Right-Click Line: Remove",
               bounds.reduced(12.0f, 3.0f).removeFromBottom(16.0f), juce::Justification::centredLeft);
}

void ChopWaveformComponent::mouseDown(const juce::MouseEvent& e)
{
    auto audio = processor.getChopAudio();
    if (!audio || audio->isEmpty()) return;

    const int totalSamples = audio->getNumSamples();
    int marker = findMarkerNearX(e.x, totalSamples);

    if (e.mods.isRightButtonDown())
    {
        if (marker > 0)
        {
            processor.removeSlice(marker);
            repaint();
        }
        return;
    }

    if (marker > 0)
    {
        draggingMarkerIndex = marker;
        return;
    }

    // Otherwise audition the clicked chop slice
    int samplePos = xToSample(e.x, totalSamples);
    auto slices = processor.getChopSlices();
    for (int i = 0; i < static_cast<int>(slices.size()); ++i)
    {
        if (samplePos >= slices[static_cast<size_t>(i)].startSample && samplePos < slices[static_cast<size_t>(i)].endSample)
        {
            processor.triggerSlice(i, 0.95f);
            repaint();
            break;
        }
    }
}

void ChopWaveformComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingMarkerIndex <= 0) return;
    auto audio = processor.getChopAudio();
    if (!audio || audio->isEmpty()) return;

    int newSample = xToSample(e.x, audio->getNumSamples());
    processor.moveSlice(draggingMarkerIndex, newSample);
    repaint();
}

void ChopWaveformComponent::mouseUp(const juce::MouseEvent&)
{
    draggingMarkerIndex = -1;
}

void ChopWaveformComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    auto audio = processor.getChopAudio();
    if (!audio || audio->isEmpty()) return;

    int samplePos = xToSample(e.x, audio->getNumSamples());
    processor.addManualSlice(samplePos);
    repaint();
}

// ============================================================================
// SyncWaveformComponent (Tab 2)
// ============================================================================
SyncWaveformComponent::SyncWaveformComponent(SolarChopAudioProcessor& proc)
    : processor(proc)
{
}

bool SyncWaveformComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isSupportedAudioExtension(f))
            return true;
    return false;
}

void SyncWaveformComponent::filesDropped(const juce::StringArray& files, int, int)
{
    fileHover = false;
    for (const auto& path : files)
    {
        if (isSupportedAudioExtension(path))
        {
            if (processor.loadSyncAudioFile(juce::File(path)))
            {
                if (onFileLoaded) onFileLoaded();
                break;
            }
        }
    }
    repaint();
}

void SyncWaveformComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    solarchop_ui::SolarHardwareLookAndFeel::drawRecessedOled(g, bounds, 9.0f);

    if (fileHover)
    {
        g.setColour(solarchop_ui::Colors::cyanLed.withAlpha(0.16f));
        g.fillRoundedRectangle(bounds.reduced(2.0f), 8.0f);
        g.setColour(solarchop_ui::Colors::cyanLed);
        g.drawRoundedRectangle(bounds.reduced(2.0f), 8.0f, 2.0f);
    }

    auto audio = processor.getSyncDisplayAudio();
    if (!audio || audio->isEmpty())
    {
        g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(0.90f));
        g.setFont(juce::Font(juce::FontOptions(16.0f).withStyle("Bold")));
        g.drawText("DROP ANY AUDIO SAMPLE TO SYNC TEMPO & CHANGE SCALE",
                   bounds.reduced(16.0f).translated(0.0f, -10.0f),
                   juce::Justification::centred);

        g.setColour(solarchop_ui::Colors::oledSubText);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText("1-Click DAW Tempo Lock  |  12 Musical Scales  |  Drag & Drop Rendered WAV Directly into Your DAW",
                   bounds.reduced(16.0f).translated(0.0f, 14.0f),
                   juce::Justification::centred);
        return;
    }

    auto waveArea = bounds.reduced(10.0f, 26.0f);
    auto params = processor.getSyncParams();
    const auto& noteNames = solarchop::getNoteNames();
    juce::String targetKey = juce::String(noteNames[static_cast<size_t>(juce::jlimit(0, 11, params.targetRoot))])
                           + " " + solarchop::getScaleDefinition(params.targetScale).name;

    juce::String modeTag = processor.isAuditioningOriginal()
                               ? "[ORIGINAL]"
                               : (processor.hasSyncedResult() ? "[SYNCED & RETUNED]" : "[READY]");

    g.setColour(processor.hasSyncedResult() && !processor.isAuditioningOriginal()
                    ? solarchop_ui::Colors::emeraldLed
                    : solarchop_ui::Colors::oledText);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    juce::String header = modeTag + "  " + processor.getSyncFileName()
                        + "   |   " + juce::String(params.sourceBPM, 1) + " -> "
                        + juce::String(processor.getProjectBPM() * params.speedMultiplier, 1) + " BPM"
                        + "   |   TARGET: " + targetKey;
    g.drawText(header, bounds.reduced(12.0f, 4.0f).removeFromTop(18.0f), juce::Justification::centredLeft);

    juce::Colour waveCol = processor.isAuditioningOriginal()
                               ? solarchop_ui::Colors::oledSubText
                               : (processor.hasSyncedResult() ? solarchop_ui::Colors::emeraldLed : solarchop_ui::Colors::solarAmber);
    drawWaveformPath(g, *audio, waveArea, waveCol);

    // Beat grid overlay on synced audio
    double bpm = processor.hasSyncedResult() && !processor.isAuditioningOriginal()
                     ? processor.getProjectBPM() * params.speedMultiplier
                     : params.sourceBPM;
    double dur = audio->getDurationSeconds();
    if (bpm > 30.0 && dur > 0.05)
    {
        double secPerBeat = 60.0 / bpm;
        g.setColour(solarchop_ui::Colors::solarAmber.withAlpha(0.22f));
        for (double t = secPerBeat; t < dur; t += secPerBeat)
        {
            float x = waveArea.getX() + static_cast<float>(t / dur) * waveArea.getWidth();
            g.drawLine(x, waveArea.getY(), x, waveArea.getBottom(), 1.0f);
        }
    }

    // Playhead
    double ph = processor.getPlayheadNormalized(1);
    if (ph > 0.0)
    {
        float px = waveArea.getX() + static_cast<float>(ph) * waveArea.getWidth();
        g.setColour(solarchop_ui::Colors::solarGlow);
        g.drawLine(px, waveArea.getY(), px, waveArea.getBottom(), 2.0f);
    }

    // Processing overlay
    if (processor.isSyncProcessing())
    {
        g.setColour(juce::Colours::black.withAlpha(0.68f));
        g.fillRoundedRectangle(bounds.reduced(2.0f), 8.0f);
        g.setColour(solarchop_ui::Colors::solarGlow);
        g.setFont(juce::Font(juce::FontOptions(15.0f).withStyle("Bold")));
        g.drawText("SYNCING TEMPO & RETUNING SCALE...", bounds, juce::Justification::centred);
    }
}

// ============================================================================
// Main SolarChopAudioProcessorEditor
// ============================================================================
SolarChopAudioProcessorEditor::SolarChopAudioProcessorEditor(SolarChopAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor(p),
      chopWaveform(p),
      syncWaveform(p)
{
    setLookAndFeel(&hardwareLnf);
    setWantsKeyboardFocus(true);

    // --- Header Bar ---
    tabChopperBtn.setClickingTogglesState(false);
    tabChopperBtn.onClick = [this] { switchTab(0); };
    addAndMakeVisible(tabChopperBtn);

    tabSyncBtn.setClickingTogglesState(false);
    tabSyncBtn.onClick = [this] { switchTab(1); };
    addAndMakeVisible(tabSyncBtn);

    playStopBtn.getProperties().set("primary", true);
    playStopBtn.onClick = [this] { processor.togglePlayback(activeTab); };
    addAndMakeVisible(playStopBtn);

    projectBpmEdit.setJustification(juce::Justification::centred);
    projectBpmEdit.setInputRestrictions(6, "0123456789.");
    projectBpmEdit.setText(juce::String(processor.getProjectBPM(), 1), juce::dontSendNotification);
    projectBpmEdit.onReturnKey = [this]
    {
        double val = projectBpmEdit.getText().getDoubleValue();
        if (val >= 40.0 && val <= 300.0)
        {
            processor.setFollowDawBpm(false);
            processor.setManualBPM(val);
            dawSyncBtn.setToggleState(false, juce::dontSendNotification);
        }
        grabKeyboardFocus();
    };
    projectBpmEdit.onFocusLost = projectBpmEdit.onReturnKey;
    addAndMakeVisible(projectBpmEdit);

    dawSyncBtn.setClickingTogglesState(true);
    dawSyncBtn.setToggleState(processor.isFollowingDawBpm(), juce::dontSendNotification);
    dawSyncBtn.onClick = [this]
    {
        processor.setFollowDawBpm(dawSyncBtn.getToggleState());
    };
    addAndMakeVisible(dawSyncBtn);

    // --- Tab 1: Beat Chopper ---
    chopWaveform.onFileLoaded = [this] { syncUiFromProcessor(); };
    addAndMakeVisible(chopWaveform);

    beatModeBox.addItem("Auto Beats", 1);
    beatModeBox.addItem("Transients", 2);
    beatModeBox.addItem("1/4 Beat Grid", 3);
    beatModeBox.addItem("1/8 Beat Grid", 4);
    beatModeBox.addItem("1/16 Beat Grid", 5);
    beatModeBox.setSelectedId(static_cast<int>(processor.getBeatGridMode()) + 1, juce::dontSendNotification);
    beatModeBox.onChange = [this]
    {
        processor.setBeatGridMode(static_cast<solarchop::BeatGridMode>(beatModeBox.getSelectedId() - 1));
        processor.reanalyzeChops();
        chopWaveform.repaint();
    };
    addAndMakeVisible(beatModeBox);

    sensitivitySlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    sensitivitySlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    sensitivitySlider.setRange(0.0, 1.0, 0.01);
    sensitivitySlider.setValue(processor.getChopSensitivity(), juce::dontSendNotification);
    sensitivitySlider.onValueChange = [this] { processor.setChopSensitivity(static_cast<float>(sensitivitySlider.getValue())); };
    sensitivitySlider.onDragEnd = [this] { processor.reanalyzeChops(); chopWaveform.repaint(); };
    addAndMakeVisible(sensitivitySlider);
    sensitivityLabel.setJustificationType(juce::Justification::centred);
    sensitivityLabel.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    addAndMakeVisible(sensitivityLabel);

    minSliceSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    minSliceSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    minSliceSlider.setRange(50.0, 500.0, 5.0);
    minSliceSlider.setValue(processor.getMinSliceMs(), juce::dontSendNotification);
    minSliceSlider.onValueChange = [this] { processor.setMinSliceMs(static_cast<float>(minSliceSlider.getValue())); };
    minSliceSlider.onDragEnd = [this] { processor.reanalyzeChops(); chopWaveform.repaint(); };
    addAndMakeVisible(minSliceSlider);
    minSliceLabel.setJustificationType(juce::Justification::centred);
    minSliceLabel.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    addAndMakeVisible(minSliceLabel);

    zeroCrossBtn.setClickingTogglesState(true);
    zeroCrossBtn.setToggleState(processor.getSnapZeroCross(), juce::dontSendNotification);
    zeroCrossBtn.onClick = [this]
    {
        processor.setSnapZeroCross(zeroCrossBtn.getToggleState());
        processor.reanalyzeChops();
        chopWaveform.repaint();
    };
    addAndMakeVisible(zeroCrossBtn);

    chokeBtn.setClickingTogglesState(true);
    chokeBtn.setToggleState(processor.isChokeEnabled(), juce::dontSendNotification);
    chokeBtn.onClick = [this] { processor.setChokeEnabled(chokeBtn.getToggleState()); };
    addAndMakeVisible(chokeBtn);

    rechopBtn.onClick = [this] { processor.reanalyzeChops(); chopWaveform.repaint(); };
    addAndMakeVisible(rechopBtn);

    loadChopBtn.onClick = [this] { openAudioFileChooser(false); };
    addAndMakeVisible(loadChopBtn);

    clearChopBtn.onClick = [this] { processor.clearChopAudio(); chopWaveform.repaint(); };
    addAndMakeVisible(clearChopBtn);

    static const char* padNotes[16] = {
        "C1", "C#1", "D1", "D#1", "E1", "F1", "F#1", "G1",
        "G#1", "A1", "A#1", "B1", "C2", "C#2", "D2", "D#2"
    };
    for (int i = 0; i < 16; ++i)
    {
        auto btn = std::make_unique<juce::TextButton>("CHOP " + juce::String(i + 1).paddedLeft('0', 2) + "\n" + padNotes[i]);
        btn->onClick = [this, i]
        {
            processor.triggerSlice(i, 0.95f);
            chopWaveform.repaint();
        };
        addAndMakeVisible(*btn);
        chopPads[static_cast<size_t>(i)] = std::move(btn);
    }

    dragSelectedChopHandle = std::make_unique<DragToDawHandle>(
        "DRAG SELECTED CHOP TO DAW",
        [this]() -> juce::StringArray
        {
            auto f = processor.exportSliceToWav(processor.getSelectedSlice());
            return f.existsAsFile() ? juce::StringArray{ f.getFullPathName() } : juce::StringArray{};
        });
    addAndMakeVisible(*dragSelectedChopHandle);

    dragAllChopsHandle = std::make_unique<DragToDawHandle>(
        "DRAG ALL CHOPS TO DAW",
        [this]() -> juce::StringArray
        {
            return processor.exportAllSlicesToWav();
        });
    addAndMakeVisible(*dragAllChopsHandle);

    // --- Tab 2: Tempo Sync & Scale ---
    syncWaveform.onFileLoaded = [this] { syncUiFromProcessor(); };
    addChildComponent(syncWaveform);

    detectedKeyLabel.setJustificationType(juce::Justification::centredLeft);
    detectedKeyLabel.setColour(juce::Label::backgroundColourId, solarchop_ui::Colors::oledBgAlt);
    detectedKeyLabel.setColour(juce::Label::textColourId, solarchop_ui::Colors::solarGlow);
    detectedKeyLabel.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
    detectedKeyLabel.setText("DETECTED KEY: --", juce::dontSendNotification);
    addChildComponent(detectedKeyLabel);

    sourceBpmLabel.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    addChildComponent(sourceBpmLabel);

    sourceBpmEdit.setJustification(juce::Justification::centred);
    sourceBpmEdit.setInputRestrictions(6, "0123456789.");
    sourceBpmEdit.setText("120.0", juce::dontSendNotification);
    sourceBpmEdit.onReturnKey = [this]
    {
        auto p = processor.getSyncParams();
        double val = sourceBpmEdit.getText().getDoubleValue();
        if (val >= 40.0 && val <= 260.0)
        {
            p.sourceBPM = val;
            processor.setSyncParams(p);
        }
        grabKeyboardFocus();
    };
    sourceBpmEdit.onFocusLost = sourceBpmEdit.onReturnKey;
    addChildComponent(sourceBpmEdit);

    auto setSpeedMult = [this](double mult)
    {
        auto p = processor.getSyncParams();
        p.speedMultiplier = mult;
        processor.setSyncParams(p);
        halfTimeBtn.setToggleState(std::abs(mult - 0.5) < 0.01, juce::dontSendNotification);
        normalTimeBtn.setToggleState(std::abs(mult - 1.0) < 0.01, juce::dontSendNotification);
        doubleTimeBtn.setToggleState(std::abs(mult - 2.0) < 0.01, juce::dontSendNotification);
        if (processor.hasSyncedResult())
            processor.applyTempoAndScaleAsync();
    };
    halfTimeBtn.onClick   = [setSpeedMult] { setSpeedMult(0.5); };
    normalTimeBtn.onClick = [setSpeedMult] { setSpeedMult(1.0); };
    doubleTimeBtn.onClick = [setSpeedMult] { setSpeedMult(2.0); };
    normalTimeBtn.setToggleState(true, juce::dontSendNotification);
    addChildComponent(halfTimeBtn);
    addChildComponent(normalTimeBtn);
    addChildComponent(doubleTimeBtn);

    syncModeBox.addItem("Pitch-Lock (WSOLA)", 1);
    syncModeBox.addItem("Tape Resample", 2);
    syncModeBox.setSelectedId(1, juce::dontSendNotification);
    syncModeBox.onChange = [this]
    {
        auto p = processor.getSyncParams();
        p.syncMode = static_cast<solarchop::SyncMode>(syncModeBox.getSelectedId() - 1);
        processor.setSyncParams(p);
    };
    addChildComponent(syncModeBox);

    oneClickSyncBtn.getProperties().set("primary", true);
    oneClickSyncBtn.onClick = [this]
    {
        pushSyncParamsAndProcess(true, true);
    };
    addChildComponent(oneClickSyncBtn);

    rootNoteLabel.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    addChildComponent(rootNoteLabel);
    const auto& noteNames = solarchop::getNoteNames();
    for (int i = 0; i < 12; ++i)
        rootNoteBox.addItem(noteNames[static_cast<size_t>(i)], i + 1);
    rootNoteBox.setSelectedId(1, juce::dontSendNotification);
    rootNoteBox.onChange = [this]
    {
        pushSyncParamsAndProcess(true, true);
    };
    addChildComponent(rootNoteBox);

    scaleLabel.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    addChildComponent(scaleLabel);
    for (int i = 0; i < static_cast<int>(solarchop::ScaleType::Count); ++i)
        scaleBox.addItem(solarchop::getScaleDefinition(static_cast<solarchop::ScaleType>(i)).name, i + 1);
    scaleBox.setSelectedId(2, juce::dontSendNotification); // Natural Minor default
    scaleBox.onChange = [this]
    {
        pushSyncParamsAndProcess(true, true);
    };
    addChildComponent(scaleBox);

    octaveLabel.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    addChildComponent(octaveLabel);
    octaveBox.addItem("-1 Oct", 1);
    octaveBox.addItem("0 Oct", 2);
    octaveBox.addItem("+1 Oct", 3);
    octaveBox.setSelectedId(2, juce::dontSendNotification);
    octaveBox.onChange = [this]
    {
        pushSyncParamsAndProcess(true, true);
    };
    addChildComponent(octaveBox);

    scaleStrengthSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    scaleStrengthSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    scaleStrengthSlider.setRange(0.0, 1.0, 0.01);
    scaleStrengthSlider.setValue(1.0, juce::dontSendNotification);
    scaleStrengthSlider.onDragEnd = [this] { pushSyncParamsAndProcess(true, true); };
    addChildComponent(scaleStrengthSlider);
    scaleStrengthLabel.setJustificationType(juce::Justification::centred);
    scaleStrengthLabel.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    addChildComponent(scaleStrengthLabel);

    loadSyncBtn.onClick = [this] { openAudioFileChooser(true); };
    addChildComponent(loadSyncBtn);

    useTab1Btn.onClick = [this]
    {
        processor.copyTab1ToTab2();
        syncUiFromProcessor();
    };
    addChildComponent(useTab1Btn);

    clearSyncBtn.onClick = [this]
    {
        processor.clearSyncAudio();
        syncUiFromProcessor();
    };
    addChildComponent(clearSyncBtn);

    syncLoopBtn.setClickingTogglesState(true);
    syncLoopBtn.setToggleState(processor.isSyncLooping(), juce::dontSendNotification);
    syncLoopBtn.onClick = [this] { processor.setSyncLooping(syncLoopBtn.getToggleState()); };
    addChildComponent(syncLoopBtn);

    abOriginalBtn.setClickingTogglesState(true);
    abOriginalBtn.onClick = [this]
    {
        processor.setAuditionOriginal(abOriginalBtn.getToggleState());
        syncWaveform.repaint();
    };
    addChildComponent(abOriginalBtn);

    exportWavBtn.onClick = [this] { exportSyncedWithDialog(); };
    addChildComponent(exportWavBtn);

    dragSyncedToDawHandle = std::make_unique<DragToDawHandle>(
        "DRAG SYNCED & RETUNED SAMPLE TO DAW",
        [this]() -> juce::StringArray
        {
            auto f = processor.exportSyncedAudioToWav();
            return f.existsAsFile() ? juce::StringArray{ f.getFullPathName() } : juce::StringArray{};
        });
    addChildComponent(*dragSyncedToDawHandle);

    switchTab(0);
    setSize(960, 620);
    startTimerHz(25);
}

SolarChopAudioProcessorEditor::~SolarChopAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void SolarChopAudioProcessorEditor::switchTab(int tabIndex)
{
    activeTab = tabIndex;
    const bool showChop = (activeTab == 0);
    const bool showSync = (activeTab == 1);

    tabChopperBtn.setToggleState(showChop, juce::dontSendNotification);
    tabSyncBtn.setToggleState(showSync, juce::dontSendNotification);

    // Tab 1 visibility
    chopWaveform.setVisible(showChop);
    beatModeBox.setVisible(showChop);
    sensitivitySlider.setVisible(showChop);
    sensitivityLabel.setVisible(showChop);
    minSliceSlider.setVisible(showChop);
    minSliceLabel.setVisible(showChop);
    zeroCrossBtn.setVisible(showChop);
    chokeBtn.setVisible(showChop);
    rechopBtn.setVisible(showChop);
    loadChopBtn.setVisible(showChop);
    clearChopBtn.setVisible(showChop);
    for (auto& pad : chopPads) pad->setVisible(showChop);
    dragSelectedChopHandle->setVisible(showChop);
    dragAllChopsHandle->setVisible(showChop);

    // Tab 2 visibility
    syncWaveform.setVisible(showSync);
    detectedKeyLabel.setVisible(showSync);
    sourceBpmLabel.setVisible(showSync);
    sourceBpmEdit.setVisible(showSync);
    halfTimeBtn.setVisible(showSync);
    normalTimeBtn.setVisible(showSync);
    doubleTimeBtn.setVisible(showSync);
    syncModeBox.setVisible(showSync);
    oneClickSyncBtn.setVisible(showSync);
    rootNoteLabel.setVisible(showSync);
    rootNoteBox.setVisible(showSync);
    scaleLabel.setVisible(showSync);
    scaleBox.setVisible(showSync);
    octaveLabel.setVisible(showSync);
    octaveBox.setVisible(showSync);
    scaleStrengthSlider.setVisible(showSync);
    scaleStrengthLabel.setVisible(showSync);
    loadSyncBtn.setVisible(showSync);
    useTab1Btn.setVisible(showSync);
    clearSyncBtn.setVisible(showSync);
    syncLoopBtn.setVisible(showSync);
    abOriginalBtn.setVisible(showSync);
    exportWavBtn.setVisible(showSync);
    dragSyncedToDawHandle->setVisible(showSync);

    repaint();
}

void SolarChopAudioProcessorEditor::syncUiFromProcessor()
{
    auto p = processor.getSyncParams();
    sourceBpmEdit.setText(juce::String(p.sourceBPM, 1), juce::dontSendNotification);

    if (processor.getSyncFileName().isNotEmpty())
        detectedKeyLabel.setText("DETECTED: " + juce::String(processor.getSyncDetectedKey().getLabel())
                                 + "  |  " + juce::String(processor.getSyncDetectedBPM(), 1) + " BPM",
                                 juce::dontSendNotification);
    else
        detectedKeyLabel.setText("DETECTED KEY: --", juce::dontSendNotification);

    rootNoteBox.setSelectedId(juce::jlimit(0, 11, p.targetRoot) + 1, juce::dontSendNotification);
    scaleBox.setSelectedId(static_cast<int>(p.targetScale) + 1, juce::dontSendNotification);
    octaveBox.setSelectedId(juce::jlimit(-1, 1, p.octaveShift) + 2, juce::dontSendNotification);

    chopWaveform.repaint();
    syncWaveform.repaint();
}

void SolarChopAudioProcessorEditor::pushSyncParamsAndProcess(bool enableTempo, bool enableScale)
{
    auto p = processor.getSyncParams();
    double srcBpm = sourceBpmEdit.getText().getDoubleValue();
    if (srcBpm >= 40.0 && srcBpm <= 260.0)
        p.sourceBPM = srcBpm;

    p.targetBPM = processor.getProjectBPM();
    p.enableTempoSync = enableTempo;
    p.enableScaleChange = enableScale;
    p.syncMode = static_cast<solarchop::SyncMode>(syncModeBox.getSelectedId() - 1);
    p.targetRoot = juce::jlimit(0, 11, rootNoteBox.getSelectedId() - 1);
    p.targetScale = static_cast<solarchop::ScaleType>(juce::jlimit(0, static_cast<int>(solarchop::ScaleType::Count) - 1, scaleBox.getSelectedId() - 1));
    p.octaveShift = octaveBox.getSelectedId() - 2;
    p.scaleStrength = static_cast<float>(scaleStrengthSlider.getValue());

    processor.setSyncParams(p);
    processor.applyTempoAndScaleAsync();
}

void SolarChopAudioProcessorEditor::openAudioFileChooser(bool forTab2)
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Select an Audio Sample (WAV, MP3, AIFF, FLAC, OGG)",
        juce::File{},
        "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");

    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(flags, [this, forTab2](const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (!file.existsAsFile()) return;
        if (forTab2)
            processor.loadSyncAudioFile(file);
        else
            processor.loadChopAudioFile(file);
        syncUiFromProcessor();
    });
}

void SolarChopAudioProcessorEditor::exportSyncedWithDialog()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Export Tempo-Synced & Retuned Sample as WAV",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile("SolarChop_Export.wav"),
        "*.wav");

    auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(flags, [this](const juce::FileChooser& fc)
    {
        auto dest = fc.getResult();
        if (dest != juce::File{})
            processor.exportSyncedAudioToWav(dest);
    });
}

bool SolarChopAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        if (!projectBpmEdit.hasKeyboardFocus(true) && !sourceBpmEdit.hasKeyboardFocus(true))
        {
            processor.togglePlayback(activeTab);
            return true;
        }
    }
    return false;
}

void SolarChopAudioProcessorEditor::timerCallback()
{
    if (!projectBpmEdit.hasKeyboardFocus(true))
    {
        auto bpmText = juce::String(processor.getProjectBPM(), 1);
        if (projectBpmEdit.getText() != bpmText)
            projectBpmEdit.setText(bpmText, juce::dontSendNotification);
    }

    playStopBtn.setButtonText(processor.isPlaying() ? "STOP" : "PLAY");

    uint32_t ver = processor.getUiStateVersion();
    if (ver != lastSeenVersion)
    {
        lastSeenVersion = ver;
        syncUiFromProcessor();
    }

    // Highlight active chop pad
    if (activeTab == 0)
    {
        int sel = processor.getSelectedSlice();
        auto slices = processor.getChopSlices();
        int count = static_cast<int>(slices.size());
        for (int i = 0; i < 16; ++i)
        {
            chopPads[static_cast<size_t>(i)]->setEnabled(i < count);
            chopPads[static_cast<size_t>(i)]->setToggleState(i == sel && i < count, juce::dontSendNotification);
        }
        chopWaveform.repaint();
    }
    else
    {
        syncWaveform.repaint();
    }
}

void SolarChopAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    solarchop_ui::SolarHardwareLookAndFeel::drawBrushedFaceplate(g, bounds);

    // Outer dark chassis border
    g.setColour(solarchop_ui::Colors::chassisRim);
    g.drawRect(bounds, 2.0f);

    // Engraved header panel
    auto header = bounds.removeFromTop(62.0f);
    g.setColour(solarchop_ui::Colors::bevelDark.withAlpha(0.55f));
    g.drawHorizontalLine(static_cast<int>(header.getBottom()), 0.0f, bounds.getWidth());

    // Brand Title
    g.setColour(solarchop_ui::Colors::espressoText);
    g.setFont(juce::Font(juce::FontOptions(22.0f).withStyle("Bold")));
    g.drawText("SOLARCHOP", 18, 10, 175, 26, juce::Justification::centredLeft);

    g.setColour(solarchop_ui::Colors::espressoMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    g.drawText("PIXYDREAMS AUDIO  |  BEAT CHOP & SCALE ENGINE", 19, 36, 260, 14, juce::Justification::centredLeft);

    // BPM label next to BPM box
    g.setColour(solarchop_ui::Colors::espressoText);
    g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    g.drawText("PROJECT BPM", getWidth() - 180, 7, 74, 14, juce::Justification::centred);

    // Tab 2 recessed deck frames
    if (activeTab == 1)
    {
        auto content = getLocalBounds().reduced(16, 0);
        content.removeFromTop(62 + 12 + 230 + 14);
        auto deckRow = content.removeFromTop(184);

        auto leftDeck = deckRow.removeFromLeft(deckRow.getWidth() / 2 - 8).toFloat();
        auto rightDeck = deckRow.withTrimmedLeft(8).toFloat();

        auto drawDeck = [&](juce::Rectangle<float> r, const juce::String& title)
        {
            g.setColour(solarchop_ui::Colors::bevelDark.withAlpha(0.32f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(solarchop_ui::Colors::bevelLight.withAlpha(0.55f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(solarchop_ui::Colors::espressoText);
            g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
            g.drawText(title, r.reduced(12.0f, 6.0f).removeFromTop(18.0f), juce::Justification::centredLeft);
        };

        drawDeck(leftDeck,  "1-CLICK PROJECT TEMPO SYNC");
        drawDeck(rightDeck, "MUSICAL SCALE & KEY CHANGER");
    }
}

void SolarChopAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(62).reduced(14, 12);

    // Brand space on left
    header.removeFromLeft(250);

    // Right side transport
    dawSyncBtn.setBounds(header.removeFromRight(58).reduced(2));
    projectBpmEdit.setBounds(header.removeFromRight(76).reduced(2, 6));
    playStopBtn.setBounds(header.removeFromRight(82).reduced(2));

    header.removeFromRight(14);
    int tabW = std::min(195, header.getWidth() / 2 - 6);
    tabChopperBtn.setBounds(header.removeFromLeft(tabW).reduced(2));
    header.removeFromLeft(6);
    tabSyncBtn.setBounds(header.removeFromLeft(tabW).reduced(2));

    auto content = area.reduced(16, 12);

    // --- Tab 1 Layout ---
    auto t1 = content;
    chopWaveform.setBounds(t1.removeFromTop(215));
    t1.removeFromTop(10);

    auto ctrlStrip = t1.removeFromTop(68);
    beatModeBox.setBounds(ctrlStrip.removeFromLeft(138).reduced(2, 16));
    ctrlStrip.removeFromLeft(8);

    auto sensArea = ctrlStrip.removeFromLeft(78);
    sensitivityLabel.setBounds(sensArea.removeFromBottom(14));
    sensitivitySlider.setBounds(sensArea);

    auto minArea = ctrlStrip.removeFromLeft(78);
    minSliceLabel.setBounds(minArea.removeFromBottom(14));
    minSliceSlider.setBounds(minArea);

    ctrlStrip.removeFromLeft(8);
    zeroCrossBtn.setBounds(ctrlStrip.removeFromLeft(74).reduced(2, 16));
    chokeBtn.setBounds(ctrlStrip.removeFromLeft(70).reduced(2, 16));
    rechopBtn.setBounds(ctrlStrip.removeFromLeft(82).reduced(2, 16));

    clearChopBtn.setBounds(ctrlStrip.removeFromRight(76).reduced(2, 16));
    loadChopBtn.setBounds(ctrlStrip.removeFromRight(106).reduced(2, 16));

    t1.removeFromTop(8);
    auto dragRow1 = t1.removeFromBottom(44);
    dragSelectedChopHandle->setBounds(dragRow1.removeFromLeft(dragRow1.getWidth() / 2 - 6).reduced(2));
    dragAllChopsHandle->setBounds(dragRow1.withTrimmedLeft(6).reduced(2));

    t1.removeFromBottom(8);
    // 16-Pad Grid (2 rows x 8 cols)
    int cols = 8;
    int rows = 2;
    int padW = t1.getWidth() / cols;
    int padH = t1.getHeight() / rows;
    for (int i = 0; i < 16; ++i)
    {
        int r = i / cols;
        int c = i % cols;
        chopPads[static_cast<size_t>(i)]->setBounds(
            t1.getX() + c * padW + 3,
            t1.getY() + r * padH + 3,
            padW - 6,
            padH - 6);
    }

    // --- Tab 2 Layout ---
    auto t2 = content;
    syncWaveform.setBounds(t2.removeFromTop(230));
    t2.removeFromTop(14);

    auto decks = t2.removeFromTop(184);
    auto leftDeck = decks.removeFromLeft(decks.getWidth() / 2 - 8).reduced(12, 28);
    auto rightDeck = decks.withTrimmedLeft(8).reduced(12, 28);

    // Left Deck: Tempo Sync
    auto tempoRow1 = leftDeck.removeFromTop(34);
    sourceBpmLabel.setBounds(tempoRow1.removeFromLeft(88));
    sourceBpmEdit.setBounds(tempoRow1.removeFromLeft(72).reduced(2));
    tempoRow1.removeFromLeft(8);
    halfTimeBtn.setBounds(tempoRow1.removeFromLeft(52).reduced(2));
    normalTimeBtn.setBounds(tempoRow1.removeFromLeft(52).reduced(2));
    doubleTimeBtn.setBounds(tempoRow1.removeFromLeft(52).reduced(2));

    leftDeck.removeFromTop(10);
    syncModeBox.setBounds(leftDeck.removeFromTop(32));
    leftDeck.removeFromTop(12);
    oneClickSyncBtn.setBounds(leftDeck.removeFromTop(42));

    // Right Deck: Scale Changer
    detectedKeyLabel.setBounds(rightDeck.removeFromTop(26));
    rightDeck.removeFromTop(8);

    auto scaleRow1 = rightDeck.removeFromTop(36);
    auto rootCol = scaleRow1.removeFromLeft(88);
    rootNoteLabel.setBounds(rootCol.removeFromTop(13));
    rootNoteBox.setBounds(rootCol);
    scaleRow1.removeFromLeft(8);

    auto scaleCol = scaleRow1.removeFromLeft(205);
    scaleLabel.setBounds(scaleCol.removeFromTop(13));
    scaleBox.setBounds(scaleCol);
    scaleRow1.removeFromLeft(8);

    auto octCol = scaleRow1;
    octaveLabel.setBounds(octCol.removeFromTop(13));
    octaveBox.setBounds(octCol);

    rightDeck.removeFromTop(8);
    auto snapRow = rightDeck.removeFromTop(58);
    auto snapKnobBox = snapRow.removeFromLeft(88);
    scaleStrengthLabel.setBounds(snapKnobBox.removeFromBottom(14));
    scaleStrengthSlider.setBounds(snapKnobBox);

    // Bottom Dock: Load / Audition / Drag-to-DAW
    t2.removeFromTop(12);
    auto dock = t2.removeFromTop(50);
    loadSyncBtn.setBounds(dock.removeFromLeft(96).reduced(2, 4));
    useTab1Btn.setBounds(dock.removeFromLeft(122).reduced(2, 4));
    clearSyncBtn.setBounds(dock.removeFromLeft(66).reduced(2, 4));
    syncLoopBtn.setBounds(dock.removeFromLeft(64).reduced(2, 4));
    abOriginalBtn.setBounds(dock.removeFromLeft(80).reduced(2, 4));
    exportWavBtn.setBounds(dock.removeFromRight(98).reduced(2, 4));
    dragSyncedToDawHandle->setBounds(dock.reduced(6, 2));
}
