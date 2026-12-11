#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/BrowserPanel.h"

// Step grid: one cell per slice step. Drag up/down to change the slice,
// tap to cycle FX (none -> reverse -> stutter -> both -> mute step -> none).
class StepGrid : public juce::Component
{
public:
    StepGrid (LoopShifterProcessor& p, int track) : proc (p), t (track) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int cellAt (juce::Point<int>) const;
    LoopShifterProcessor& proc;
    int t;
    int dragCell = -1, dragStartSlice = 0;
    bool dragged = false;
};

class TrackStrip : public juce::Component
{
public:
    TrackStrip (LoopShifterProcessor&, int track, std::function<void (int)> openBrowser);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void setupKnob (juce::Slider&, juce::Label&, const juce::String& text);

    LoopShifterProcessor& proc;
    int t;
    StepGrid grid;
    juce::TextButton fileBtn, loadBtn { "Browse" }, shuffleBtn { "Shuffle" }, scrambleBtn { "Scramble" }, resetBtn { "Reset" };
    juce::ToggleButton muteBtn { "Mute" };
    juce::ComboBox slicesBox, barsBox;
    juce::Label slicesLbl, barsLbl;
    juce::Slider amount, reverse, stutter, gain, pan;
    juce::Label amountLbl, reverseLbl, stutterLbl, gainLbl, panLbl;
    std::vector<std::unique_ptr<SliderAtt>> sliderAtts;
    std::unique_ptr<ComboAtt> slicesAtt, barsAtt;
    std::unique_ptr<ButtonAtt> muteAtt;
    juce::String lastLabel;
};

class LoopShifterEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    explicit LoopShifterEditor (LoopShifterProcessor&);
    ~LoopShifterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    void timerCallback() override;
    void openBrowser (int track);

    LoopShifterProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    juce::OwnedArray<TrackStrip> strips;
    juce::TextButton browseBtn { "Browse Files" };
    juce::Slider master;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt;
    BrowserPanel browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopShifterEditor)
};
