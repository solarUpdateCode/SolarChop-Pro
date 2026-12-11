#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "SolarChopUI.h"

// ============================================================================
// Reusable Drag-to-DAW Hardware Handle Component
// ============================================================================
class DragToDawHandle : public juce::Component
{
public:
    DragToDawHandle(const juce::String& labelText, std::function<juce::StringArray()> fileProviderFn);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovered = false; repaint(); }

private:
    juce::String text;
    std::function<juce::StringArray()> provideFiles;
    bool hovered = false;
    bool dragTriggered = false;
    juce::String statusHint;
};

// ============================================================================
// Tab 1: Interactive OLED Beat-Chopper Waveform Display
// ============================================================================
class ChopWaveformComponent : public juce::Component,
                              public juce::FileDragAndDropTarget
{
public:
    explicit ChopWaveformComponent(SolarChopAudioProcessor& proc);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { fileHover = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override            { fileHover = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override;

    std::function<void()> onFileLoaded;

private:
    int xToSample(int x, int totalSamples) const;
    float sampleToX(int sample, int totalSamples) const;
    int findMarkerNearX(int x, int totalSamples) const;

    SolarChopAudioProcessor& processor;
    bool fileHover = false;
    int draggingMarkerIndex = -1;
};

// ============================================================================
// Tab 2: Interactive OLED Tempo-Sync & Scale Waveform Display
// ============================================================================
class SyncWaveformComponent : public juce::Component,
                              public juce::FileDragAndDropTarget
{
public:
    explicit SyncWaveformComponent(SolarChopAudioProcessor& proc);

    void paint(juce::Graphics& g) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { fileHover = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override            { fileHover = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override;

    std::function<void()> onFileLoaded;

private:
    SolarChopAudioProcessor& processor;
    bool fileHover = false;
};

// ============================================================================
// Main Plugin Editor (Two-Tab Brushed Champagne-Copper Hardware UI)
// ============================================================================
class SolarChopAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      public juce::DragAndDropContainer,
                                      private juce::Timer
{
public:
    explicit SolarChopAudioProcessorEditor(SolarChopAudioProcessor&);
    ~SolarChopAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void timerCallback() override;
    void switchTab(int tabIndex);
    void syncUiFromProcessor();
    void pushSyncParamsAndProcess(bool enableTempo, bool enableScale);
    void openAudioFileChooser(bool forTab2);
    void exportSyncedWithDialog();

    SolarChopAudioProcessor& processor;
    solarchop_ui::SolarHardwareLookAndFeel hardwareLnf;
    int activeTab = 0; // 0 = Beat Chopper, 1 = Tempo Sync & Scale
    uint32_t lastSeenVersion = 0;

    // --- Header Bar ---
    juce::TextButton tabChopperBtn { "1. BEAT CHOPPER" };
    juce::TextButton tabSyncBtn    { "2. TEMPO SYNC & SCALE" };
    juce::TextButton playStopBtn   { "PLAY" };
    juce::TextEditor projectBpmEdit;
    juce::TextButton dawSyncBtn    { "DAW" };

    // --- Tab 1 Components ---
    ChopWaveformComponent chopWaveform;
    juce::ComboBox beatModeBox;
    juce::Slider sensitivitySlider;
    juce::Label sensitivityLabel { {}, "SENSITIVITY" };
    juce::Slider minSliceSlider;
    juce::Label minSliceLabel { {}, "MIN SLICE" };
    juce::TextButton zeroCrossBtn { "ZERO-X" };
    juce::TextButton chokeBtn     { "CHOKE" };
    juce::TextButton rechopBtn    { "RE-CHOP" };
    juce::TextButton loadChopBtn  { "LOAD AUDIO" };
    juce::TextButton clearChopBtn { "CLEAR" };

    std::array<std::unique_ptr<juce::TextButton>, 16> chopPads;
    std::unique_ptr<DragToDawHandle> dragSelectedChopHandle;
    std::unique_ptr<DragToDawHandle> dragAllChopsHandle;

    // --- Tab 2 Components ---
    SyncWaveformComponent syncWaveform;
    juce::Label detectedKeyLabel;
    juce::Label sourceBpmLabel { {}, "SAMPLE BPM" };
    juce::TextEditor sourceBpmEdit;
    juce::TextButton halfTimeBtn   { "0.5x" };
    juce::TextButton normalTimeBtn { "1x" };
    juce::TextButton doubleTimeBtn { "2x" };
    juce::ComboBox syncModeBox;
    juce::TextButton oneClickSyncBtn { "SYNC TO PROJECT TEMPO (1-CLICK)" };

    juce::Label rootNoteLabel { {}, "KEY / ROOT" };
    juce::ComboBox rootNoteBox;
    juce::Label scaleLabel { {}, "TARGET SCALE" };
    juce::ComboBox scaleBox;
    juce::Label octaveLabel { {}, "OCTAVE" };
    juce::ComboBox octaveBox;
    juce::Slider scaleStrengthSlider;
    juce::Label scaleStrengthLabel { {}, "SCALE SNAP" };

    juce::TextButton loadSyncBtn    { "LOAD AUDIO" };
    juce::TextButton useTab1Btn     { "USE TAB 1 AUDIO" };
    juce::TextButton clearSyncBtn   { "CLEAR" };
    juce::TextButton syncLoopBtn    { "LOOP" };
    juce::TextButton abOriginalBtn  { "A/B ORIG" };
    juce::TextButton exportWavBtn   { "SAVE WAV..." };
    std::unique_ptr<DragToDawHandle> dragSyncedToDawHandle;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SolarChopAudioProcessorEditor)
};
