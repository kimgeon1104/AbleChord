#include "PluginEditor.h"

namespace
{
const juce::Colour kBg { 0xff1e2126 }, kPanel { 0xff2a2e35 }, kAccent { 0xffffa53d }, kText { 0xffd8dce2 },
    kDim { 0xff7d848f };
constexpr int kMainW = 900, kSideW = 270, kW = kMainW + kSideW, kH = 794;
constexpr int kAreaH = 284; // keyboard / grid area height
constexpr int kMacroTop = 284;
constexpr int kMacroH = 136;
constexpr int kKeysTop = kMacroTop + kMacroH + 8;
constexpr int kKeysH = kH - kKeysTop - 10;     // keys panel height
constexpr int kPatTop = kH - 2;                // Multi pattern panel, same height as Keys
constexpr int kHMulti = kPatTop + kKeysH + 10; // window height with Multi on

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
    makeToggle (ledHold, ledHoldAtt, "ledHold", "LED hold");
    makeToggle (polyInput, polyInputAtt, "polyInput", "Poly input");
    makeToggle (shortTap, shortTapAtt, "shortTap", "Short tap = 1 hit");
    shortTap.setTooltip ("A key released before its first hit (Retrigger off, or Multi waiting for the grid) still plays one hit");
    polyInput.setTooltip ("Every held key is an input: in Relative mode each key plays the shifted keys, "
                          "and in Multi Hold each key runs its own pattern. Off = last key only.");
    ledHold.setTooltip ("Repeats of an unchanged note keep sounding instead of note-off + note-on. "
                        "With Gate 100% Launchpad pads stay lit without flicker.");

    // --- macros & presets
    for (int i = 0; i < 4; ++i)
        makeKnob (macros[(size_t) i], "macro" + juce::String (i + 1), "Macro " + juce::String (i + 1));
    storeBtn.onClick = [this] { proc.storePreset(); refreshPresets(); };
    deleteBtn.onClick = [this] { proc.deletePreset(); refreshPresets(); };
    presetBox.setTextWhenNothingSelected ("Stored presets");
    presetBox.onChange = [this] {
        const int i = presetBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) presetKeys.size()) proc.recallPreset (presetKeys[(size_t) i]);
    };
    presetInfo.setColour (juce::Label::textColourId, kDim);
    presetInfo.setFont (juce::FontOptions (12.0f));
    for (auto* c : std::initializer_list<juce::Component*> { &storeBtn, &deleteBtn, &presetBox, &presetInfo })
        addAndMakeVisible (*c);

    // --- global tracks
    nameLbl.setText ("Name", juce::dontSendNotification);
    regLbl.setText ("Register", juce::dontSendNotification);
    outLbl.setText ("Output", juce::dontSendNotification);
    outTrackLbl.setText ("Out track", juce::dontSendNotification);
    for (auto* l : { &nameLbl, &regLbl, &outLbl, &outTrackLbl })
    {
        l->setColour (juce::Label::textColourId, kDim);
        addAndMakeVisible (*l);
    }
    for (auto* l : { &regInfo, &outInfo })
    {
        l->setColour (juce::Label::textColourId, kDim);
        l->setFont (juce::FontOptions (12.0f));
        l->setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (*l);
    }
    nameEdit.setText (proc.getPluginName(), juce::dontSendNotification);
    nameEdit.setColour (juce::TextEditor::backgroundColourId, kPanel.brighter (0.1f));
    nameEdit.setColour (juce::TextEditor::outlineColourId, kDim);
    nameEdit.setColour (juce::TextEditor::focusedOutlineColourId, kAccent);
    nameEdit.setColour (juce::TextEditor::textColourId, kText);
    nameEdit.onReturnKey = [this] { proc.setPluginName (nameEdit.getText()); nameEdit.setText (proc.getPluginName(), false); refreshTracks(); };
    nameEdit.onFocusLost = nameEdit.onReturnKey;
    addAndMakeVisible (nameEdit);

    regTrackBox.addItem ("Off", 1);
    for (int t = 1; t <= ac::kNumTracks; ++t)
    {
        regTrackBox.addItem ("Track " + juce::String (t), t + 1);
        outTrackBox.addItem ("Track " + juce::String (t), t);
    }
    outModeBox.addItemList ({ "Local", "Global", "Off" }, 1);
    for (auto* c : { &regTrackBox, &outModeBox, &outTrackBox })
        addAndMakeVisible (*c);
    regTrackAtt = std::make_unique<ComboAtt> (proc.apvts, "regTrack", regTrackBox);
    outModeAtt = std::make_unique<ComboAtt> (proc.apvts, "outMode", outModeBox);
    outTrackAtt = std::make_unique<ComboAtt> (proc.apvts, "outTrack", outTrackBox);
    regTrackBox.onChange = [this] {
        juce::Component::SafePointer<AbleChordEditor> sp (this);
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->moveSelfToTop(); });
    };

    // --- layer sidebar
    layersTitle.setFont (juce::FontOptions (11.0f));
    layersTitle.setColour (juce::Label::textColourId, kDim);
    layersHint.setFont (juce::FontOptions (11.0f));
    layersHint.setColour (juce::Label::textColourId, kDim);
    layersHint.setJustificationType (juce::Justification::topLeft);
    layersHint.setText ("Top = highest layer.\nHold a card, then drag\nto change the order.", juce::dontSendNotification);
    layers.accent = kAccent;
    layers.onReorder = [this] (const std::vector<int>& ids) {
        if (layersTrack > 0) ac::GlobalBus::get().reorder (layersTrack, ids);
    };
    layersView.setViewedComponent (&layers, false);
    layersView.setScrollBarsShown (true, false);
    layersView.setScrollBarThickness (8);
    for (auto* c : std::initializer_list<juce::Component*> { &layersTitle, &layersHint, &layersView })
        addAndMakeVisible (*c);

    // --- keys: shared model for keyboard and Launchpad views
    keyModel.getVel = [this] (int n) {
        const int L = editingLayer();
        if (L < 0) return proc.getKeyVel (n);
        const auto& layer = proc.getPattern().layers[(size_t) L];
        if (layer.anim) return (int) layer.frames[(size_t) editingFrame()][(size_t) n];
        return (int) layer.keyVel[(size_t) n];
    };
    keyModel.setVel = [this] (int n, int v) { setKeyVelRouted (n, v); };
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
    addChildComponent (colours);
    colours.onPick = nullptr; // the picked colour is the brush for painting pads
    colours.onApplyAll = [this] (int idx) {
        for (int n = 0; n < mp::kNumKeys; ++n)
            if (keyModel.getVel (n) > 0) setKeyVelRouted (n, idx);
        keysChanged();
    };

    viewBox.addItemList ({ "Keyboard", "Launchpad" }, 1);
    viewBox.onChange = [this] { setView (viewBox.getSelectedItemIndex()); };
    addAndMakeVisible (viewBox);
    refreshLayoutBox();
    layoutBox.onChange = [this] {
        const int id = layoutBox.getSelectedId();
        if (id == 5000) { newCustomLayout(); setLayoutEditing (true); return; }
        setLpLayout (id - 1);
    };
    addChildComponent (layoutBox);
    editLayoutBtn.setTooltip ("Edit a custom layout (editing a built-in one makes a custom copy first)");
    editLayoutBtn.onClick = [this] {
        if (editingLayout) { setLayoutEditing (false); return; }
        if (currentLayoutId < ac::kCustomBase) newCustomLayout();
        setLayoutEditing (true);
    };
    editLayoutBtn.setComponentID ("editLayout");
    addChildComponent (editLayoutBtn);
    addChildComponent (layoutEditor);
    layoutEditor.getLayout = [this] { return customLayout(); };
    layoutEditor.onChanged = [this] {
        if (auto* l = customLayout())
        {
            grid.setLayoutData (*l);
            colours.setPalette (l->palette);
        }
        refreshLayoutBox();
        updateKeyInfo();
    };
    layoutEditor.onDone = [this] { setLayoutEditing (false); };
    layoutEditor.onDelete = [this] {
        const int idx = currentLayoutId - ac::kCustomBase;
        if (idx < 0 || idx >= (int) proc.customLayouts.size()) return;
        proc.customLayouts.erase (proc.customLayouts.begin() + idx);
        setLayoutEditing (false);
        refreshLayoutBox();
        setLpLayout (0);
    };
    grid.onCellSelect = [this] (int c, int r) { layoutEditor.selectCell (c, r); };
    grid.onCellWheel = [this] (int d) { layoutEditor.wheel (d); };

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

    clearBtn.onClick = [this] {
        const int L = editingLayer();
        if (L >= 0) proc.editPattern ([L] (pt::Pattern& pat) { pat.layers[(size_t) L].keyVel.fill (0); });
        else proc.clearKeys();
        keyModel.focused = -1;
        keysChanged();
    };

    // --- Multi pattern
    multiBtn.setButtonText ("Multi");
    multiBtn.setTooltip ("Play a pattern of layers (timeline below) instead of the plain trigger modes");
    addAndMakeVisible (multiBtn);
    multiAtt = std::make_unique<ButtonAtt> (proc.apvts, "multi", multiBtn);
    addChildComponent (patternPanel);
    patternPanel.context().onSelect = [this] { keyModel.focused = -1; keysChanged(); };
    patternPanel.onPatternChanged = [this] { keysChanged(); };
    patternPanel.onRangeChanged = [this] { keysChanged(); };
    patternPanel.onImportGif = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Import an animated GIF", juce::File(), "*.gif");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
                                  if (fc.getResult().existsAsFile()) importGif (fc.getResult());
                              });
    };
    grid.getBrush = [this] { return colours.getIndex(); };
    grid.onEyedrop = [this] (int v) { colours.showIndex (v); };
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
    refreshTracks();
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
        if (const int v = keyModel.getVel (n); v > 0)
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
        const int v = keyModel.getVel (hoverNote);
        txt << (v > 0 ? "   vel " + juce::String (v) : juce::String ("   off"));
    }
    else
    {
        if (const int L = editingLayer(); L >= 0)
        {
            txt << "[" << proc.getPattern().layers[(size_t) L].name;
            if (proc.getPattern().layers[(size_t) L].anim) txt << " - frame " << (editingFrame() + 1);
            txt << "]  ";
        }
        txt << count << " key" << (count == 1 ? "" : "s");
        if (count > 0) txt << ":  " << names.joinIntoString (rel ? " " : ", ") << (count > 10 ? " ..." : "");
    }
    keyInfo.setText (txt, juce::dontSendNotification);

    if (grid.isVisible())
        modeHint.setText (rel ? juce::String ("Relative pitch mode shifts every pad: use Absolute with the Launchpad view")
                              : grid.layoutHint(),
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
    editLayoutBtn.setVisible (view == 1);
    if (view != 1 && editingLayout) setLayoutEditing (false);
    colours.setVisible (view == 1 && ! editingLayout);
    layoutEditor.setVisible (view == 1 && editingLayout);
    updateKeyInfo();
}

ac::LpLayout AbleChordEditor::layoutFor (int id) const
{
    const int idx = id - ac::kCustomBase;
    if (idx >= 0 && idx < (int) proc.customLayouts.size()) return proc.customLayouts[(size_t) idx];
    return ac::launchpadLayout (id);
}

ac::LpLayout* AbleChordEditor::customLayout()
{
    const int idx = currentLayoutId - ac::kCustomBase;
    return (idx >= 0 && idx < (int) proc.customLayouts.size()) ? &proc.customLayouts[(size_t) idx] : nullptr;
}

void AbleChordEditor::refreshLayoutBox()
{
    layoutBox.clear (juce::dontSendNotification);
    juce::String lastModel;
    const auto& layouts = ac::launchpadLayouts();
    for (int i = 0; i < (int) layouts.size(); ++i)
    {
        if (layouts[(size_t) i].model != lastModel)
        {
            lastModel = layouts[(size_t) i].model;
            layoutBox.addSectionHeading (lastModel);
        }
        layoutBox.addItem (layouts[(size_t) i].model.replace ("Launchpad ", "") + "  -  " + layouts[(size_t) i].name, i + 1);
    }
    layoutBox.addSectionHeading ("Custom");
    for (int i = 0; i < (int) proc.customLayouts.size(); ++i)
        layoutBox.addItem ("Custom  -  " + proc.customLayouts[(size_t) i].name, ac::kCustomBase + i + 1);
    if ((int) proc.customLayouts.size() < ac::kMaxCustom)
        layoutBox.addItem ("+ New custom layout", 5000);
    layoutBox.setSelectedId (currentLayoutId + 1, juce::dontSendNotification);
}

void AbleChordEditor::newCustomLayout()
{
    if ((int) proc.customLayouts.size() >= ac::kMaxCustom) return;
    auto l = layoutFor (currentLayoutId);
    l.model = "Custom";
    l.name = l.name + " (copy)";
    l.hint = "Custom layout: edit it with Edit.";
    proc.customLayouts.push_back (l);
    currentLayoutId = ac::kCustomBase + (int) proc.customLayouts.size() - 1;
    refreshLayoutBox();
    setLpLayout (currentLayoutId);
}

void AbleChordEditor::setLayoutEditing (bool on)
{
    editingLayout = on && customLayout() != nullptr;
    const bool lp = viewBox.getSelectedItemIndex() == 1;
    grid.setEditMode (editingLayout);
    layoutEditor.setVisible (editingLayout && lp);
    colours.setVisible (! editingLayout && lp);
    editLayoutBtn.setButtonText (editingLayout ? "Done" : "Edit");
    layoutEditor.refresh();
}

void AbleChordEditor::setLpLayout (int layout)
{
    const bool custom = layout >= ac::kCustomBase && layout - ac::kCustomBase < (int) proc.customLayouts.size();
    if (! custom) layout = juce::jlimit (0, (int) ac::launchpadLayouts().size() - 1, layout);
    currentLayoutId = layout;
    proc.apvts.state.setProperty ("lpLayout", layout, nullptr);
    layoutBox.setSelectedId (layout + 1, juce::dontSendNotification);
    grid.setLayoutData (layoutFor (layout));
    colours.setPalette (grid.layout().palette);
    if (editingLayout && ! custom) setLayoutEditing (false);
    layoutEditor.refresh();
    colourFocus = -2; // re-show the focused pad in the new palette
    keysChanged();
    updateKeyInfo();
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
        velEdit.setText (on ? juce::String (keyModel.getVel (f)) : juce::String(), juce::dontSendNotification);
    velEdit.setEnabled (on);
    keyboard.repaint();
    grid.repaint();
    updateKeyInfo();
}

void AbleChordEditor::refreshPresets()
{
    const auto& all = proc.getPresets().all();
    presetKeys.clear();
    presetBox.clear (juce::dontSendNotification);
    int id = 1;
    for (auto& [k, en] : all)
    {
        int count = 0;
        for (auto v : en.settings.keyVel) count += v > 0;
        presetBox.addItem (ac::macroKeyText (k) + (en.settings.multi ? "   (Multi, " + juce::String ((int) en.pattern.layers.size()) + " layers)"
                                                                     : "   (" + juce::String (count) + " keys)"), id++);
        presetKeys.push_back (k);
    }
    presetBox.setTextWhenNothingSelected ("Stored presets (" + juce::String ((int) all.size()) + ")");

    const auto key = proc.currentMacroKey();
    const bool stored = proc.getPresets().get (key) != nullptr;
    for (size_t i = 0; i < presetKeys.size(); ++i)
        if (presetKeys[i] == key) presetBox.setSelectedItemIndex ((int) i, juce::dontSendNotification);
    presetInfo.setText ("Macros " + ac::macroKeyText (key) + (stored ? "   = stored preset (edits auto-save)" : "   = no preset (Store to save)"),
                        juce::dontSendNotification);
    presetInfo.setColour (juce::Label::textColourId, stored ? kAccent : kDim);
    deleteBtn.setEnabled (stored);
    seenPresetsVersion = proc.presetsVersion.load();
    seenMacroKey = key;
}

void AbleChordEditor::refreshTracks()
{
    auto& bus = ac::GlobalBus::get();
    const int reg = (int) proc.apvts.getRawParameterValue ("regTrack")->load();
    const int outMode = juce::roundToInt (proc.apvts.getRawParameterValue ("outMode")->load());
    const bool global = outMode == 1, off = outMode == 2;
    const int out = (int) proc.apvts.getRawParameterValue ("outTrack")->load();
    regInfo.setText (reg > 0 ? "Publishes its notes to Track " + juce::String (reg) : juce::String ("Not registered: notes stay local"),
                     juce::dontSendNotification);
    outInfo.setText (global ? "Outputs Track " + juce::String (out) + " merged (1 block late)"
                     : off  ? (reg > 0 ? juce::String ("Output off: only feeds Track ") + juce::String (reg)
                                       : juce::String ("Output off and not registered: no effect"))
                            : juce::String ("Outputs this plugin's own notes"),
                     juce::dontSendNotification);
    outInfo.setColour (juce::Label::textColourId, off && reg == 0 ? kAccent : kDim);
    outTrackBox.setEnabled (global);

    // Sidebar shows the track this plugin is registered to, else the one it outputs.
    layersTrack = reg > 0 ? reg : (global ? out : 0);
    std::vector<LayerList::Entry> entries;
    if (layersTrack > 0)
        for (auto& m : bus.membersOf (layersTrack))
            entries.push_back ({ m.id, bus.nameOf (m.id), m.layer, m.id == proc.getBusId() });
    layersTitle.setText (layersTrack > 0 ? "LAYERS  -  TRACK " + juce::String (layersTrack) : juce::String ("LAYERS"),
                         juce::dontSendNotification);
    layers.emptyText = layersTrack > 0 ? "No plugins registered on this track yet."
                                       : "Register this plugin to a global track (or output one) to see its layers.";
    layers.setEntries (std::move (entries));
    const int listH = (int) layers.getEntries().size() * (LayerList::kCardH + LayerList::kGap);
    layers.setSize (layersView.getMaximumVisibleWidth(), juce::jmax (layersView.getHeight(), listH));
}

void AbleChordEditor::moveSelfToTop()
{
    const int reg = (int) proc.apvts.getRawParameterValue ("regTrack")->load();
    if (reg <= 0) { refreshTracks(); return; }
    int top = 0;
    for (auto& m : ac::GlobalBus::get().membersOf (reg))
        if (m.id != proc.getBusId()) top = juce::jmax (top, m.layer);
    if (auto* p = proc.apvts.getParameter ("layer"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jmin (ac::kMaxLayer, top + 1)));
    refreshTracks();
}

int AbleChordEditor::editingLayer() const
{
    if (proc.apvts.getRawParameterValue ("multi")->load() < 0.5f) return -1;
    const int n = (int) proc.getPattern().layers.size();
    return n > 0 ? juce::jlimit (0, n - 1, patternPanel.selectedLayer()) : -1;
}

int AbleChordEditor::editingFrame() const
{
    auto& c = const_cast<PatternPanel&> (patternPanel).context();
    return c.hasRange() ? juce::jlimit (0, pt::kMaxSteps - 1, c.lo()) : 0;
}

bool AbleChordEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".gif")) return true;
    return false;
}

void AbleChordEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".gif")) { importGif (juce::File (f)); return; }
}

void AbleChordEditor::importGif (const juce::File& file)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data)) return;
    const auto frames = gif::Decoder::decode (data.getData(), data.getSize());

    gifimport::Options opt;
    const double bpm = proc.uiBpm.load();
    opt.stepMs = sync.getToggleState() ? 60000.0 / juce::jmax (1.0, bpm) * mp::divisionQuarters (division.getSelectedItemIndex())
                                       : 1000.0 / juce::jmax (0.01, (double) rate.slider.getValue());
    const auto res = gifimport::convert (frames, grid.layout(), opt, "GIF " + file.getFileNameWithoutExtension());
    if (res.error.isNotEmpty() || res.length == 0)
    {
        patternPanel.setInfoMessage ("GIF import failed: " + (res.error.isNotEmpty() ? res.error : juce::String ("empty animation")));
        return;
    }
    if (proc.getPattern().layers.size() >= (size_t) pt::kMaxLayers)
    {
        patternPanel.setInfoMessage ("GIF import: the pattern already has 16 layers");
        return;
    }

    // Multi on, Launchpad view, new animation layer on top.
    if (auto* m = proc.apvts.getParameter ("multi")) m->setValueNotifyingHost (1.0f);
    proc.editPattern ([&] (pt::Pattern& pat) {
        pat.layers.insert (pat.layers.begin(), res.layer);
        pat.length = juce::jlimit (1, pt::kMaxSteps, juce::jmax (res.length, pat.layers.size() == 1 ? 1 : pat.length));
    });
    setView (1);
    auto& ctx = patternPanel.context();
    ctx.selected = -1;
    ctx.select (0);
    ctx.setRange (0, 0);
    patternPanel.setInfoMessage ("Imported " + juce::String (res.framesUsed) + " of " + juce::String (res.framesTotal)
                                 + " frames -> " + juce::String (res.length) + " steps on " + grid.layout().name);
}

void AbleChordEditor::setKeyVelRouted (int note, int vel)
{
    const int L = editingLayer();
    if (L >= 0)
    {
        const int f = editingFrame();
        proc.editPattern ([=] (pt::Pattern& pat) {
            auto& layer = pat.layers[(size_t) L];
            auto& slot = layer.anim ? layer.frames[(size_t) f][(size_t) note] : layer.keyVel[(size_t) note];
            slot = (juce::uint8) juce::jlimit (0, 127, vel);
        });
    }
    else
        proc.setKeyVel (note, vel);
}

void AbleChordEditor::timerCallback()
{
    updateEnablement();

    // Multi: grow the window by the pattern panel.
    const bool multi = proc.apvts.getRawParameterValue ("multi")->load() > 0.5f;
    if (multi != shownMulti)
    {
        shownMulti = multi;
        patternPanel.setVisible (multi);
        setSize (kW, multi ? kHMulti : kH);
        keyModel.focused = -1;
        keysChanged();
    }
    if (multi)
    {
        const double bpm = proc.uiBpm.load();
        const bool synced = sync.getToggleState();
        const double ms = synced ? 60000.0 / juce::jmax (1.0, bpm) * mp::divisionQuarters (division.getSelectedItemIndex())
                                 : 1000.0 / juce::jmax (0.01, (double) rate.slider.getValue());
        // Which trigger rule drives the pattern (main Mode + Release options).
        const int m = mode.getSelectedItemIndex();
        const bool fr = fireOnRelease.getToggleState(), la = latch.getToggleState();
        const bool rel = pitchMode.getSelectedItemIndex() == 1;
        juce::String how;
        if (m == 2) how = rel ? "Always: loops, shifted by the last input" : "Always: loops (Absolute)";
        else if (m == 1 && fr && la) how = "Release: starts on release, loops until next press";
        else if (m == 1 && fr) how = "Release: plays once on release";
        else if (m == 1 && la) how = "Latch: press starts, loops until next press";
        patternPanel.setTriggerState (how.isEmpty(), "Trigger panel -> " + how + ". The play mode and Loop below apply when Mode is Hold.");
        patternPanel.setStepInfo ("1 step = "
                                  + (synced ? division.getText() + " @ " + juce::String (bpm, 1) + " BPM"
                                            : juce::String (rate.slider.getValue(), 2) + " Hz")
                                  + "  (" + juce::String (ms, 1) + " ms)");
    }
    if (proc.presetsVersion.load() != seenPresetsVersion || proc.currentMacroKey() != seenMacroKey)
        refreshPresets();
    if (++trackTick % 5 == 0) refreshTracks();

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
    g.fillRoundedRectangle (10.0f, 44.0f, kMainW - 20.0f, 112.0f, 6.0f);
    g.fillRoundedRectangle (10.0f, 164.0f, kMainW - 20.0f, 112.0f, 6.0f);
    g.fillRoundedRectangle (10.0f, (float) kMacroTop, kMainW - 20.0f, (float) kMacroH, 6.0f);
    g.fillRoundedRectangle (10.0f, (float) kKeysTop, kMainW - 20.0f, (float) (kH - kKeysTop - 10), 6.0f);
    if (shownMulti) g.fillRoundedRectangle (10.0f, (float) kPatTop, kMainW - 20.0f, (float) kKeysH, 6.0f);
    g.fillRoundedRectangle ((float) kMainW - 2.0f, 44.0f, (float) kSideW - 8.0f, (float) (getHeight() - 54), 6.0f); // global track + layers sidebar
    g.setColour (kDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("GLOBAL TRACK", kMainW + 8, 48, 200, 14, juce::Justification::centredLeft);
    g.setColour (kBg);
    g.drawHorizontalLine (228, (float) kMainW + 6, (float) kW - 16);
    g.setColour (kPanel);

    g.setColour (kDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("TRIGGER", 20, 46, 100, 14, juce::Justification::centredLeft);
    g.drawText ("CLOCK", 20, 166, 100, 14, juce::Justification::centredLeft);
    g.drawText ("MACROS  (4 values = preset address)", 20, kMacroTop + 2, 300, 14, juce::Justification::centredLeft);
    g.setColour (kBg);
    g.setColour (kDim);
    g.drawText ("KEYS   click: select / focus   right-click: remove   0-9 + Enter or Up/Down: velocity of focused key",
                20, kKeysTop + 2, kMainW - 40, 14, juce::Justification::centredLeft);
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
    polyInput.setBounds (580, y + 4, 160, 24);
    shortTap.setBounds (580, y + 34, 170, 24);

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
    ledHold.setBounds (700, y + 34, 140, 24);

    // --- Macros & presets
    y = kMacroTop + 20;
    for (int i = 0; i < 4; ++i)
    {
        macros[(size_t) i].label.setBounds (20 + i * 62, y - 4, 62, 18);
        macros[(size_t) i].slider.setBounds (24 + i * 62, y + 12, 56, 70);
    }
    storeBtn.setBounds (272, y + 4, 80, 24);
    deleteBtn.setBounds (360, y + 4, 80, 24);
    presetBox.setBounds (272, y + 36, 168, 24);
    presetInfo.setBounds (20, y + 90, 430, 18);

    // --- Keys
    y = kKeysTop + 20;
    viewBox.setBounds (20, y, 110, 24);
    multiBtn.setBounds (136, y, 66, 24);
    layoutBox.setBounds (206, y, 182, 24);
    editLayoutBtn.setBounds (392, y, 50, 24);
    defaultVelLbl.setBounds (446, y, 50, 24);
    defaultVel.setBounds (496, y, 74, 24);
    clearBtn.setBounds (576, y, 52, 24);
    focusLbl.setBounds (632, y, 188, 24);
    velEdit.setBounds (824, y, 56, 24);

    const juce::Rectangle<int> area (20, y + 30, kMainW - 40, kAreaH);
    keyView.setBounds (area.withHeight (KeyboardSelector::kLaneH + KeyboardSelector::kWhiteH + 10));
    grid.setBounds (area.withWidth (330));
    colours.setBounds (area.withTrimmedLeft (346).withTrimmedRight (4).reduced (0, 2));
    layoutEditor.setBounds (area.withTrimmedLeft (356).withTrimmedRight (8).reduced (0, 4));
    keyInfo.setBounds (20, area.getBottom() + 2, (kMainW - 40) / 2, 18);
    modeHint.setBounds (kMainW / 2, area.getBottom() + 2, kMainW / 2 - 20, 18);

    // --- Layer sidebar
    const int sx = kMainW + 8, sw = kSideW - 28, lw = 58, cx = sx + lw, cw = sw - lw;
    nameLbl.setBounds (sx - 2, 68, lw, 24);
    nameEdit.setBounds (cx, 68, cw, 24);
    regLbl.setBounds (sx - 2, 98, lw, 24);
    regTrackBox.setBounds (cx, 98, cw, 24);
    outLbl.setBounds (sx - 2, 128, lw, 24);
    outModeBox.setBounds (cx, 128, cw, 24);
    outTrackLbl.setBounds (sx - 2, 158, lw, 24);
    outTrackBox.setBounds (cx, 158, cw, 24);
    regInfo.setBounds (sx - 2, 188, sw, 16);
    outInfo.setBounds (sx - 2, 204, sw, 16);

    layersTitle.setBounds (sx - 2, 236, sw, 16);
    layersHint.setBounds (sx - 2, 254, sw, 40);
    layersView.setBounds (sx, 300, sw + 4, getHeight() - 300 - 18);
    patternPanel.setBounds (20, kPatTop + 6, kMainW - 40, kKeysH - 14);
    layers.setSize (layersView.getMaximumVisibleWidth(), juce::jmax (layersView.getHeight(), layers.getHeight()));
}
