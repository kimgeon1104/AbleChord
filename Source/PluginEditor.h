#pragma once
#include "PluginProcessor.h"
#include "KeyboardSelector.h"
#include "LaunchpadGrid.h"

class AbleChordEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AbleChordEditor (AbleChordProcessor&);
    ~AbleChordEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateEnablement();
    void updateKeyInfo();
    void setView (int view);       // 0 = keyboard, 1 = Launchpad
    void setLpLayout (int layout); // LaunchpadGrid::Layout
    void applyVelEdit();
    void keysChanged();

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Labeled
    {
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<SliderAtt> att;
    };

    void makeKnob (Labeled&, const juce::String& id, const juce::String& text);
    void makeCombo (juce::ComboBox&, juce::Label&, std::unique_ptr<ComboAtt>&, const juce::String& id, const juce::String& text);
    void makeToggle (juce::ToggleButton&, std::unique_ptr<ButtonAtt>&, const juce::String& id, const juce::String& text);

    AbleChordProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    juce::ComboBox mode, pitchMode, division;
    juce::Label modeLbl, pitchModeLbl, divisionLbl;
    std::unique_ptr<ComboAtt> modeAtt, pitchModeAtt, divisionAtt;

    juce::ToggleButton fireOnRelease, latch, sync, retrigger, runStopped, thru;
    std::unique_ptr<ButtonAtt> fireOnReleaseAtt, latchAtt, syncAtt, retriggerAtt, runStoppedAtt, thruAtt;

    Labeled velWeight, rate, gate, channel;

    // Keys
    KeyModel keyModel;
    KeyboardSelector keyboard { keyModel };
    LaunchpadGrid grid { keyModel };
    juce::Viewport keyView;
    juce::ComboBox viewBox, layoutBox;
    juce::Label focusLbl;
    juce::TextEditor velEdit;
    juce::Slider defaultVel;
    juce::Label defaultVelLbl, keyInfo, modeHint;
    std::unique_ptr<SliderAtt> defaultVelAtt;
    juce::TextButton clearBtn { "Clear" };
    int seenKeysVersion = -1, hoverNote = -1;

    juce::Label status;
    bool ledOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbleChordEditor)
};
