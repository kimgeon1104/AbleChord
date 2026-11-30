#include "PluginEditor.h"

namespace
{
const juce::Colour kBg { 0xff1e2126 }, kPanel { 0xff2a2e35 }, kAccent { 0xffffa53d }, kText { 0xffd8dce2 },
    kDim { 0xff7d848f };
constexpr int kW = 900, kH = 650;
constexpr int kAreaH = 284; // keyboard / grid area height
constexpr int kKeysTop = 284;

juce::String nn (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 3); }
} // namespace

AbleChordEditor::AbleChordEditor (AbleChordProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    lnf.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    lnf.setColour (juce::Slider::thumbColourId, kAccent);
    lnf.setColour (juce::Slider::trackColourId, kAccent.withAlpha (0.7f));
    lnf.setColour (juce::Slider::backgroundColourId, kPanel.brighter (0.15f));
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, kPanel.brighter (0.45f));
    lnf.setColour (juce::Slider::textBoxOutlineColourId, kPanel.brighter (0.3f));
    lnf.setColour (juce::ToggleButton::tickColourId, kAccent);
    lnf.setColour (juce::ToggleButton::textColourId, kText);
    lnf.setColour (juce::Label::textColourId, kText);
    lnf.setColour (juce::ComboBox::backgroundColourId, kPanel.brighter (0.1f));
    lnf.setColour (juce::ComboBox::outlineColourId, kDim);
    lnf.setColour (juce::TextButton::buttonColourId, kPanel.brighter (0.15f));
    lnf.setColour (juce::ScrollBar::thumbColourId, kDim);
    setLookAndFeel (&lnf);

    makeCombo (mode, modeLbl, modeAtt, "mode", "Mode");
    makeToggle (fireOnRelease, fireOnReleaseAtt, "fireOnRelease", "Fire on Release");
    makeToggle (latch, latchAtt, "latch", "Latch until next");
    makeCombo (pitchMode, pitchModeLbl, pitchModeAtt, "pitchMode", "Pitch Mode");
    makeKnob (velWeight, "velWeight", "In-Vel Wt");

    makeToggle (sync, syncAtt, "sync", "Tempo Sync");
    makeCombo (division, divisionLbl, divisionAtt, "division", "Division");
    makeKnob (rate, "rateHz", "Rate");
    makeKnob (gate, "gate", "Gate");
    makeKnob (channel, "channel", "Channel");
    makeToggle (retrigger, retriggerAtt, "retrigger", "Retrigger");
    makeToggle (runStopped, runStoppedAtt, "runStopped", "Run when stopped");
    makeToggle (thru, thruAtt, "thru", "MIDI Thru");

    // --- keys: shared model for keyboard and Launchpad views
    keyModel.getVel = [this] (int n) { return proc.getKeyVel (n); };
    keyModel.setVel = [this] (int n, int v) { proc.setKeyVel (n, v); };
    keyModel.getDefaultVel = [this] { return (int) proc.apvts.getRawParameterValue ("defaultVel")->load(); };
    keyModel.onChange = [this] { keysChanged(); };
    keyModel.onDigit = [this] (juce::juce_wchar c) {
        if (! keyModel.isOn (keyModel.focused)) return;
        velEdit.grabKeyboardFocus();
        velEdit.setText (juce::String::charToString (c), juce::dontSendNotification);
        velEdit.moveCaretToEnd();
    };

    keyboard.onHover = [this] (int n) { hoverNote = n; updateKeyInfo(); };
    grid.onHover = [this] (int n) { hoverNote = n; updateKeyInfo(); };
    keyboard.accent = grid.accent = kAccent;
    keyView.setViewedComponent (&keyboard, false);
    keyView.setScrollBarsShown (false, true);
    keyView.setScrollBarThickness (10);
    addAndMakeVisible (keyView);
    addChildComponent (grid);

    viewBox.addItemList ({ "Keyboard", "Launchpad" }, 1);
    viewBox.onChange = [this] { setView (viewBox.getSelectedItemIndex()); };
    addAndMakeVisible (viewBox);
    layoutBox.addItemList ({ "Session / Programmer (11-89)", "User 1 drum (36-99)" }, 1);
    layoutBox.onChange = [this] { setLpLayout (layoutBox.getSelectedItemIndex()); };
    addChildComponent (layoutBox);

    focusLbl.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (focusLbl);
    velEdit.setInputRestrictions (3, "0123456789");
    velEdit.setJustification (juce::Justification::centred);
    velEdit.setColour (juce::TextEditor::backgroundColourId, kPanel.brighter (0.1f));
    velEdit.setColour (juce::TextEditor::outlineColourId, kDim);
    velEdit.setColour (juce::TextEditor::focusedOutlineColourId, kAccent);
    velEdit.setColour (juce::TextEditor::textColourId, kText);
    velEdit.setSelectAllWhenFocused (true);
    velEdit.onReturnKey = [this] { applyVelEdit(); };
    velEdit.onFocusLost = [this] { applyVelEdit(); };
    velEdit.onEscapeKey = [this] { keysChanged(); };
    addAndMakeVisible (velEdit);

    defaultVel.setSliderStyle (juce::Slider::LinearBar);
    defaultVel.setColour (juce::Slider::trackColourId, kAccent.withAlpha (0.55f));
    defaultVel.setColour (juce::Slider::textBoxTextColourId, kText);
    addAndMakeVisible (defaultVel);
    defaultVelAtt = std::make_unique<SliderAtt> (proc.apvts, "defaultVel", defaultVel);
    defaultVelLbl.setText ("New vel", juce::dontSendNotification);
    defaultVelLbl.setColour (juce::Label::textColourId, kDim);
    addAndMakeVisible (defaultVelLbl);

    clearBtn.onClick = [this] { proc.clearKeys(); keyModel.focused = -1; keysChanged(); };
    addAndMakeVisible (clearBtn);

    for (auto* l : { &keyInfo, &modeHint })
    {
        l->setColour (juce::Label::textColourId, kDim);
        l->setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (*l);
    }
    keyInfo.setJustificationType (juce::Justification::centredLeft);
    modeHint.setJustificationType (juce::Justification::centredRight);

    status.setJustificationType (juce::Justification::centredRight);
    status.setColour (juce::Label::textColourId, kDim);
    addAndMakeVisible (status);

    setSize (kW, kH);
    keyView.setViewPosition ((int) (KeyboardSelector::whiteIndex (36) * KeyboardSelector::kWhiteW), 0); // start at C1
    keyModel.focused = keyModel.neighbour (-1, +1);
    setLpLayout ((int) proc.apvts.state.getProperty ("lpLayout", 0));
    setView ((int) proc.apvts.state.getProperty ("keysView", 0));
    startTimerHz (20);
    timerCallback(); // sync markers/labels immediately instead of after the first tick
}

AbleChordEditor::~AbleChordEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AbleChordEditor::makeKnob (Labeled& k, const juce::String& id, const juce::String& text)
{
    k.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
}

void AbleChordEditor::makeCombo (juce::ComboBox& c, juce::Label& l, std::unique_ptr<ComboAtt>& att,
                                 const juce::String& id, const juce::String& text)
{
    c.addItemList (proc.apvts.getParameter (id)->getAllValueStrings(), 1);
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (c);
    addAndMakeVisible (l);
    att = std::make_unique<ComboAtt> (proc.apvts, id, c);
}

void AbleChordEditor::makeToggle (juce::ToggleButton& b, std::unique_ptr<ButtonAtt>& att, const juce::String& id,
                                  const juce::String& text)
{
    b.setButtonText (text);
    addAndMakeVisible (b);
    att = std::make_unique<ButtonAtt> (proc.apvts, id, b);
}

void AbleChordEditor::updateEnablement()
{
    const bool isRelease = mode.getSelectedItemIndex() == 1;
    fireOnRelease.setEnabled (isRelease);
    latch.setEnabled (isRelease);

    const bool synced = sync.getToggleState();
    division.setEnabled (synced);
    rate.slider.setEnabled (! synced);
    rate.slider.setAlpha (synced ? 0.35f : 1.0f);
    runStopped.setEnabled (synced);
}

void AbleChordEditor::updateKeyInfo()
{
    const bool rel = pitchMode.getSelectedItemIndex() == 1;
    int count = 0;
    juce::StringArray names;
    for (int n = 0; n < mp::kNumKeys; ++n)
        if (const int v = proc.getKeyVel (n); v > 0)
        {
            ++count;
            if (names.size() < 10)
                names.add (rel ? (n - mp::kRootNote >= 0 ? "+" : "") + juce::String (n - mp::kRootNote) : nn (n));
        }

    juce::String txt;
    if (hoverNote >= 0)
    {
        txt << nn (hoverNote) << " [" << hoverNote << "]";
        if (rel) txt << " (" << (hoverNote - mp::kRootNote >= 0 ? "+" : "") << (hoverNote - mp::kRootNote) << ")";
        const int v = proc.getKeyVel (hoverNote);
        txt << (v > 0 ? "   vel " + juce::String (v) : juce::String ("   off"));
    }
    else
    {
        txt << count << " key" << (count == 1 ? "" : "s");
        if (count > 0) txt << ":  " << names.joinIntoString (rel ? " " : ", ") << (count > 10 ? " ..." : "");
    }
    keyInfo.setText (txt, juce::dontSendNotification);

    if (grid.isVisible())
        modeHint.setText ("Launchpad view: pads map to note numbers; " + juce::String (rel ? "Relative mode shifts them by (key - C2)!" : "use Absolute pitch mode"),
                          juce::dontSendNotification);
    else
    modeHint.setText (rel ? "Relative: output = input + (key - C2)   [blue = C2 ref, green = input]"
                          : "Absolute: selected keys out, input pitch ignored",
                      juce::dontSendNotification);
}

void AbleChordEditor::setView (int view)
{
    view = juce::jlimit (0, 1, view);
    proc.apvts.state.setProperty ("keysView", view, nullptr); // UI-only, saved with the plugin state
    viewBox.setSelectedItemIndex (view, juce::dontSendNotification);
    keyView.setVisible (view == 0);
    grid.setVisible (view == 1);
    layoutBox.setVisible (view == 1);
    updateKeyInfo();
}

void AbleChordEditor::setLpLayout (int layout)
{
    layout = juce::jlimit (0, 1, layout);
    proc.apvts.state.setProperty ("lpLayout", layout, nullptr);
    layoutBox.setSelectedItemIndex (layout, juce::dontSendNotification);
    grid.setLayout ((LaunchpadGrid::Layout) layout);
}

void AbleChordEditor::applyVelEdit()
{
    const auto t = velEdit.getText().trim();
    if (t.isNotEmpty() && keyModel.isOn (keyModel.focused))
        keyModel.setFocusedVel (t.getIntValue()); // calls keysChanged()
    else
        keysChanged();
    if (velEdit.hasKeyboardFocus (false))
        (grid.isVisible() ? static_cast<juce::Component&> (grid) : keyboard).grabKeyboardFocus();
}

void AbleChordEditor::keysChanged()
{
    const int f = keyModel.focused;
    const bool on = keyModel.isOn (f);
    focusLbl.setText (on ? "Key " + nn (f) + " (" + juce::String (f) + ")  vel" : juce::String ("Select a key  vel"),
                      juce::dontSendNotification);
    if (! velEdit.hasKeyboardFocus (false))
        velEdit.setText (on ? juce::String (proc.getKeyVel (f)) : juce::String(), juce::dontSendNotification);
    velEdit.setEnabled (on);
    keyboard.repaint();
    grid.repaint();
    updateKeyInfo();
}

void AbleChordEditor::timerCallback()
{
    updateEnablement();

    const bool on = proc.uiRunning.load();
    if (on != ledOn) { ledOn = on; repaint (0, 0, 60, 44); }

    const bool rel = pitchMode.getSelectedItemIndex() == 1;
    const int ref = rel ? mp::kRootNote : -1;
    const int in = rel ? proc.uiLastNote.load() : -1;
    const int ver = proc.keysVersion.load();
    if (ref != keyboard.referenceNote || in != keyboard.inputNote || ver != seenKeysVersion)
    {
        keyboard.referenceNote = ref;
        keyboard.inputNote = in;
        seenKeysVersion = ver;
        keysChanged();
    }
    updateKeyInfo();

    status.setText (juce::String (proc.uiBpm.load(), 1) + " BPM", juce::dontSendNotification);
}

void AbleChordEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    g.setColour (ledOn ? kAccent : kPanel.brighter (0.2f));
    g.fillEllipse (16.0f, 15.0f, 14.0f, 14.0f);
    g.setColour (kText);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("AbleChord", 38, 8, 200, 28, juce::Justification::centredLeft);

    g.setColour (kPanel);
    g.fillRoundedRectangle (10.0f, 44.0f, kW - 20.0f, 112.0f, 6.0f);
    g.fillRoundedRectangle (10.0f, 164.0f, kW - 20.0f, 112.0f, 6.0f);
    g.fillRoundedRectangle (10.0f, (float) kKeysTop, kW - 20.0f, (float) (kH - kKeysTop - 10), 6.0f);

    g.setColour (kDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("TRIGGER", 20, 46, 100, 14, juce::Justification::centredLeft);
    g.drawText ("CLOCK", 20, 166, 100, 14, juce::Justification::centredLeft);
    g.drawText ("KEYS   click: select / focus   right-click: remove   0-9 + Enter or Up/Down: velocity of focused key",
                20, kKeysTop + 2, kW - 40, 14, juce::Justification::centredLeft);
}

void AbleChordEditor::resized()
{
    status.setBounds (kW - 220, 8, 205, 28);

    // --- Trigger row
    int y = 62;
    modeLbl.setBounds (20, y, 110, 20);
    mode.setBounds (20, y + 22, 110, 26);
    fireOnRelease.setBounds (145, y + 4, 150, 24);
    latch.setBounds (145, y + 34, 150, 24);
    pitchModeLbl.setBounds (320, y, 120, 20);
    pitchMode.setBounds (320, y + 22, 120, 26);
    velWeight.label.setBounds (460, y - 4, 90, 18);
    velWeight.slider.setBounds (465, y + 12, 80, 76);

    // --- Clock row
    y = 182;
    sync.setBounds (20, y + 4, 120, 24);
    divisionLbl.setBounds (145, y, 90, 20);
    division.setBounds (145, y + 22, 90, 26);
    rate.label.setBounds (250, y - 4, 80, 18);
    rate.slider.setBounds (250, y + 12, 80, 76);
    gate.label.setBounds (340, y - 4, 80, 18);
    gate.slider.setBounds (340, y + 12, 80, 76);
    channel.label.setBounds (430, y - 4, 80, 18);
    channel.slider.setBounds (430, y + 12, 80, 76);
    retrigger.setBounds (530, y + 4, 150, 24);
    runStopped.setBounds (530, y + 34, 150, 24);
    thru.setBounds (700, y + 4, 140, 24);

    // --- Keys
    y = kKeysTop + 20;
    viewBox.setBounds (20, y, 110, 24);
    layoutBox.setBounds (138, y, 210, 24);
    defaultVelLbl.setBounds (356, y, 56, 24);
    defaultVel.setBounds (412, y, 96, 24);
    clearBtn.setBounds (516, y, 56, 24);
    focusLbl.setBounds (580, y, 240, 24);
    velEdit.setBounds (824, y, 56, 24);

    const juce::Rectangle<int> area (20, y + 30, kW - 40, kAreaH);
    keyView.setBounds (area.withHeight (KeyboardSelector::kLaneH + KeyboardSelector::kWhiteH + 10));
    grid.setBounds (area);
    keyInfo.setBounds (20, area.getBottom() + 2, (kW - 40) / 2, 18);
    modeHint.setBounds (kW / 2, area.getBottom() + 2, kW / 2 - 20, 18);
}
