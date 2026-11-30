#pragma once
#include "PluginProcessor.h"
#include "KeyboardSelector.h"
#include "LaunchpadGrid.h"
#include "LayerList.h"
#include "ColourPicker.h"
#include "PatternEditor.h"
#include "LayoutEditor.h"
#include "GifImport.h"

class AbleChordEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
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
    void setLpLayout (int layout); // index into ac::launchpadLayouts()
    void applyVelEdit();
    void keysChanged();
    void refreshPresets();
    void refreshTracks();
    void moveSelfToTop();   // after registering to a track from the UI: become the top layer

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
    juce::TooltipWindow tooltips { this, 600 };

    juce::ComboBox mode, pitchMode, division;
    juce::Label modeLbl, pitchModeLbl, divisionLbl;
    std::unique_ptr<ComboAtt> modeAtt, pitchModeAtt, divisionAtt;

    juce::ToggleButton fireOnRelease, latch, sync, retrigger, runStopped, thru, ledHold, polyInput, shortTap;
    std::unique_ptr<ButtonAtt> fireOnReleaseAtt, latchAtt, syncAtt, retriggerAtt, runStoppedAtt, thruAtt, ledHoldAtt, polyInputAtt, shortTapAtt;

    Labeled velWeight, rate, gate, channel;

    // Keys
    KeyModel keyModel;
    KeyboardSelector keyboard { keyModel };
    LaunchpadGrid grid { keyModel };
    ColourPanel colours;
    int colourFocus = -2;
    juce::Viewport keyView;
    juce::ComboBox viewBox, layoutBox;
    juce::Label focusLbl;
    juce::TextEditor velEdit;
    juce::Slider defaultVel;
    juce::Label defaultVelLbl, keyInfo, modeHint;
    std::unique_ptr<SliderAtt> defaultVelAtt;
    juce::TextButton clearBtn { "Clear" };

    // Multi pattern
    juce::ToggleButton multiBtn;
    std::unique_ptr<ButtonAtt> multiAtt;
    PatternPanel patternPanel { proc };
    bool shownMulti = false;
    int editingLayer() const; // pattern layer the keys panel edits, or -1
    void setKeyVelRouted (int note, int vel);
    int editingFrame() const; // animation layer: step whose frame the keys panel edits

    // GIF import
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
public:
    void importGif (const juce::File& f);
private:
    std::unique_ptr<juce::FileChooser> chooser;

    // Custom Launchpad layouts
    LayoutEditorPanel layoutEditor;
    juce::TextButton editLayoutBtn { "Edit" };
    int currentLayoutId = 0;   // built-in index, or ac::kCustomBase + custom index
    bool editingLayout = false;
    ac::LpLayout layoutFor (int id) const;
    ac::LpLayout* customLayout();
    void refreshLayoutBox();
    void newCustomLayout();
    void setLayoutEditing (bool on);
    int seenKeysVersion = -1, hoverNote = -1;

    // Macros & presets
    std::array<Labeled, 4> macros;
    juce::TextButton storeBtn { "Store" }, deleteBtn { "Delete" };
    juce::ComboBox presetBox;
    juce::Label presetInfo;
    std::vector<juce::uint32> presetKeys;
    int seenPresetsVersion = -1;
    juce::uint32 seenMacroKey = 0xffffffffu;

    // Global tracks
    juce::Label nameLbl, regLbl, outLbl, outTrackLbl, regInfo, outInfo;
    juce::TextEditor nameEdit;
    juce::ComboBox regTrackBox, outModeBox, outTrackBox;
    std::unique_ptr<ComboAtt> regTrackAtt, outModeAtt, outTrackAtt;

    // Layer sidebar
    LayerList layers;
    juce::Viewport layersView;
    juce::Label layersTitle, layersHint;
    int layersTrack = 0;
    int trackTick = 0;

    juce::Label status;
    bool ledOn = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbleChordEditor)
};
