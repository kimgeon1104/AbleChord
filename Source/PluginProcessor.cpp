#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
} // namespace

AbleChordProcessor::AbleChordProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // State tag and PLUGIN_CODE (MPls) are kept from the MidiPulse era so saved sets still load.
      apvts (*this, nullptr, "MidiPulse", createLayout())
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    for (int i = 0; i < 4; ++i) prm.macro[i] = get (("macro" + juce::String (i + 1)).toRawUTF8());
    prm.mode = get ("mode");           prm.fireOnRelease = get ("fireOnRelease");
    prm.latch = get ("latch");         prm.pitchMode = get ("pitchMode");
    prm.velWeight = get ("velWeight"); prm.sync = get ("sync");
    prm.division = get ("division");   prm.rateHz = get ("rateHz");
    prm.gate = get ("gate");           prm.channel = get ("channel");
    prm.thru = get ("thru");           prm.retrigger = get ("retrigger");
    prm.runStopped = get ("runStopped"); prm.ledHold = get ("ledHold"); prm.multi = get ("multi"); prm.polyInput = get ("polyInput");
    prm.patSync = get ("patSync");     prm.shortTap = get ("shortTap");
    prm.regTrack = get ("regTrack");   prm.layer = get ("layer");
    prm.outMode = get ("outMode");     prm.outTrack = get ("outTrack");
    mp::EventList::rawFormatOk(); // run the one-time MidiBuffer format check off the audio thread

    for (auto& k : keyVel) k = 0;
    keyVel[mp::kRootNote] = 100; // default: C2 selected (= input note itself in Relative mode)
    ac::GlobalBus::get().setName (busId, getPluginName());
    ac::GlobalBus::get().registerInstance (busId, [this] (int layer) {
        if (auto* p = apvts.getParameter ("layer"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) layer));
    });
    startTimerHz (15);
}

AbleChordProcessor::~AbleChordProcessor()
{
    stopTimer();
    ac::GlobalBus::get().unregisterInstance (busId);
    if (curRegTrack > 0) ac::GlobalBus::get().track (curRegTrack).setMember (busId, 0, false);
    ac::GlobalBus::get().setName (busId, {});
}

void AbleChordProcessor::setPluginName (const juce::String& n)
{
    const auto name = n.trim().isEmpty() ? "AbleChord " + juce::String (busId) : n.trim();
    apvts.state.setProperty ("name", name, nullptr);
    ac::GlobalBus::get().setName (busId, name);
}

juce::uint32 AbleChordProcessor::currentMacroKey() const
{
    return ac::macroKey ((int) prm.macro[0]->load(), (int) prm.macro[1]->load(), (int) prm.macro[2]->load(),
                         (int) prm.macro[3]->load());
}

void AbleChordProcessor::storePreset()
{
    presets.set (currentMacroKey(), readSettings(), pattern);
    ++presetsVersion;
}

void AbleChordProcessor::deletePreset()
{
    presets.remove (currentMacroKey());
    ++presetsVersion;
}

void AbleChordProcessor::recallPreset (juce::uint32 key)
{
    const int v[4] = { (int) ((key >> 21) & 127), (int) ((key >> 14) & 127), (int) ((key >> 7) & 127), (int) (key & 127) };
    for (int i = 0; i < 4; ++i)
        if (auto* p = apvts.getParameter ("macro" + juce::String (i + 1)))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) v[i]));
}

void AbleChordProcessor::applySettings (const mp::Settings& s)
{
    auto set = [this] (const char* id, float value) {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    set ("mode", (float) (int) s.mode);
    set ("fireOnRelease", s.fireOnRelease ? 1.0f : 0.0f);
    set ("latch", s.latch ? 1.0f : 0.0f);
    set ("pitchMode", (float) (int) s.pitchMode);
    set ("velWeight", s.velWeight * 100.0f);
    set ("sync", s.sync ? 1.0f : 0.0f);
    set ("division", (float) s.division);
    set ("rateHz", (float) s.rateHz);
    set ("gate", s.gate * 100.0f);
    set ("channel", (float) s.channel);
    set ("thru", s.thru ? 1.0f : 0.0f);
    set ("retrigger", s.retrigger ? 1.0f : 0.0f);
    set ("runStopped", s.runWhenStopped ? 1.0f : 0.0f);
    set ("ledHold", s.ledHold ? 1.0f : 0.0f);
    set ("multi", s.multi ? 1.0f : 0.0f);
    set ("polyInput", s.polyInput ? 1.0f : 0.0f);
    set ("patSync", (float) s.patSync);
    set ("shortTap", s.shortTap ? 1.0f : 0.0f);
    for (int n = 0; n < mp::kNumKeys; ++n)
        keyVel[(size_t) n] = s.keyVel[(size_t) n];
    ++keysVersion;
}

void AbleChordProcessor::publishPattern()
{
    auto c = pt::Compiled::from (pattern);
    patternLive.store (c.get(), std::memory_order_release);
    patternRetired.push_back (std::move (c));
    if (patternRetired.size() > 64) patternRetired.erase (patternRetired.begin());
    ++patternVersion;
}

void AbleChordProcessor::editPattern (const std::function<void (pt::Pattern&)>& fn)
{
    fn (pattern);
    publishPattern();
}

void AbleChordProcessor::setPattern (const pt::Pattern& p)
{
    pattern = p;
    publishPattern();
}

void AbleChordProcessor::timerCallback()
{
    // Multi switched on with an empty pattern: start from the current keys.
    if (prm.multi->load() > 0.5f && pattern.layers.empty())
    {
        std::array<juce::uint8, 128> keys {};
        for (int n = 0; n < 128; ++n) keys[(size_t) n] = (juce::uint8) keyVel[(size_t) n].load();
        setPattern (pt::Pattern::fromKeys (keys));
    }

    const auto key = currentMacroKey();
    const auto* p = presets.get (key);
    if (key != lastTimerKey)
    {
        // macros moved: show the stored preset in the controls (audio already uses it)
        lastTimerKey = key;
        if (p != nullptr)
        {
            applySettings (p->settings);
            setPattern (p->pattern);
            patternSyncedVersion = patternVersion.load();
        }
    }
    else if (p != nullptr && (readSettings() != p->settings || patternVersion.load() != patternSyncedVersion))
    {
        // controls or pattern edited while a preset is active: keep the preset in sync (auto-save)
        presets.set (key, readSettings(), pattern);
        patternSyncedVersion = patternVersion.load();
        ++presetsVersion;
    }
    uiPresetActive = presets.get (key) != nullptr;
}

void AbleChordProcessor::setKeyVel (int note, int vel)
{
    if (note < 0 || note >= mp::kNumKeys) return;
    keyVel[(size_t) note] = juce::jlimit (0, 127, vel);
    ++keysVersion;
}

void AbleChordProcessor::clearKeys()
{
    for (auto& k : keyVel) k = 0;
    ++keysVersion;
}

juce::String AbleChordProcessor::keysToString() const
{
    juce::StringArray parts;
    for (int n = 0; n < mp::kNumKeys; ++n)
        if (const int v = keyVel[(size_t) n].load(); v > 0)
            parts.add (juce::String (n) + ":" + juce::String (v));
    return parts.joinIntoString (",");
}

void AbleChordProcessor::keysFromString (const juce::String& str)
{
    for (auto& k : keyVel) k = 0;
    for (auto& part : juce::StringArray::fromTokens (str, ",", ""))
    {
        const int n = part.upToFirstOccurrenceOf (":", false, false).getIntValue();
        const int v = part.fromFirstOccurrenceOf (":", false, false).getIntValue();
        if (n >= 0 && n < mp::kNumKeys)
            keyVel[(size_t) n] = juce::jlimit (0, 127, v);
    }
    ++keysVersion;
}

APVTS::ParameterLayout AbleChordProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;

    // Macros first: Live's device panel lists parameters in this order (IDs are string-hashed,
    // so the order doesn't affect saved automation).
    for (int i = 1; i <= 4; ++i)
        l.add (std::make_unique<AudioParameterInt> (ParameterID { "macro" + String (i), 1 }, "Macro " + String (i), 0, 127, 0));


    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode",
                                                   StringArray { "Hold", "Release", "Always" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "fireOnRelease", 1 }, "Fire On Release", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "latch", 1 }, "Latch Until Next", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "pitchMode", 1 }, "Pitch Mode",
                                                   StringArray { "Absolute", "Relative" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "velWeight", 1 }, "Input Vel Weight",
                                                  NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Tempo Sync", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "division", 1 }, "Division",
                                                   mp::divisionNames(), 10));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "rateHz", 1 }, "Rate",
                                                  NormalisableRange<float> (0.1f, 50.0f, 0.01f, 0.35f), 8.0f,
                                                  AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gate", 1 }, "Gate",
                                                  NormalisableRange<float> (1.0f, 100.0f, 1.0f), 50.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "channel", 1 }, "MIDI Channel", 1, 16, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "thru", 1 }, "MIDI Thru", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "retrigger", 1 }, "Retrigger", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "runStopped", 1 }, "Run When Stopped", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "ledHold", 1 }, "LED Hold", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "multi", 1 }, "Multi", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "polyInput", 1 }, "Poly Input", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "patSync", 1 }, "Multi Start",
                                                   StringArray { "On press", "Next grid step", "Lock to song" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "shortTap", 1 }, "Short Tap Hit", false));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "defaultVel", 1 }, "Default Velocity", 1, 127, 100));

    l.add (std::make_unique<AudioParameterInt> (
        ParameterID { "regTrack", 1 }, "Register Track", 0, ac::kNumTracks, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("Off") : String (v); })));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "layer", 1 }, "Layer", 1, ac::kMaxLayer, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "outMode", 1 }, "Output", StringArray { "Local", "Global", "Off" }, 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "outTrack", 1 }, "Output Track", 1, ac::kNumTracks, 1));
    return l;
}

mp::Settings AbleChordProcessor::readSettings() const
{
    mp::Settings s;
    s.mode = (mp::Mode) (int) prm.mode->load();
    s.fireOnRelease = prm.fireOnRelease->load() > 0.5f;
    s.latch = prm.latch->load() > 0.5f;
    s.pitchMode = (mp::PitchMode) (int) prm.pitchMode->load();
    s.velWeight = prm.velWeight->load() / 100.0f;
    s.sync = prm.sync->load() > 0.5f;
    s.division = (int) prm.division->load();
    s.rateHz = prm.rateHz->load();
    s.gate = prm.gate->load() / 100.0f;
    s.channel = (int) prm.channel->load();
    s.thru = prm.thru->load() > 0.5f;
    s.retrigger = prm.retrigger->load() > 0.5f;
    s.runWhenStopped = prm.runStopped->load() > 0.5f;
    s.ledHold = prm.ledHold->load() > 0.5f;
    s.multi = prm.multi->load() > 0.5f;
    s.polyInput = prm.polyInput->load() > 0.5f;
    s.patSync = juce::jlimit (0, 2, (int) prm.patSync->load());
    s.shortTap = prm.shortTap->load() > 0.5f;
    for (int n = 0; n < mp::kNumKeys; ++n)
        s.keyVel[(size_t) n] = (juce::uint8) keyVel[(size_t) n].load (std::memory_order_relaxed);
    return s;
}

void AbleChordProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    engine.prepare (sr);
    player.prepare (sr);

}

void AbleChordProcessor::updateMembership (bool active)
{
    const int reg = active ? (int) prm.regTrack->load() : 0;
    const int layer = (int) prm.layer->load();
    if (reg == curRegTrack && layer == curLayer) return;
    auto& bus = ac::GlobalBus::get();
    if (curRegTrack > 0 && curRegTrack != reg) bus.track (curRegTrack).setMember (busId, 0, false);
    if (reg > 0) bus.track (reg).setMember (busId, layer, true);
    curRegTrack = reg;
    curLayer = layer;
}

void AbleChordProcessor::trackInput (const juce::MidiBuffer& in, int numSamples)
{
    samplesSinceOn += numSamples;
    for (const auto e : in)
    {
        const auto msg = e.getMessage();
        if (msg.isNoteOn())
        {
            inputHeld[(size_t) msg.getNoteNumber()] = (juce::uint8) juce::jmax (1, (int) msg.getVelocity());
            lastOnNote = msg.getNoteNumber();
            lastOnVel = msg.getVelocity();
            samplesSinceOn = numSamples - e.samplePosition;
        }
        else if (msg.isNoteOff()) inputHeld[(size_t) msg.getNoteNumber()] = 0;
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) inputHeld.fill (0);
    }
}

void AbleChordProcessor::handOverInput (bool toMulti, const mp::Settings& s, const mp::HostTime& t, const pt::Compiled* pat)
{
    bool any = false;
    for (int n = 0; n < 128; ++n)
    {
        if (inputHeld[(size_t) n] == 0) continue;
        any = true;
        const auto on = juce::MidiMessage::noteOn (1, n, inputHeld[(size_t) n]);
        if (toMulti) player.inject (on, s, pat);
        else engine.inject (on, s, t, localBuf, 0);
    }
    // A tap that ended just before the switch (key already up) still triggers the new engine.
    if (! any && lastOnNote >= 0 && samplesSinceOn < sampleRate * 0.1)
    {
        const auto on = juce::MidiMessage::noteOn (1, lastOnNote, (juce::uint8) juce::jmax (1, lastOnVel));
        const auto off = juce::MidiMessage::noteOff (1, lastOnNote);
        if (toMulti) { player.inject (on, s, pat); player.inject (off, s, pat); }
        else { engine.inject (on, s, t, localBuf, 0); engine.inject (off, s, t, localBuf, 0); }
    }
}

void AbleChordProcessor::trackLocal (const mp::EventList& m)
{
    for (auto& e : m.list())
    {
        if (e.isNoteOn()) localSounding[(size_t) e.note()] = (juce::uint8) e.channel();
        else if (e.isNoteOff()) localSounding[(size_t) e.note()] = 0;
    }
}

void AbleChordProcessor::flushOutput (mp::EventList& out, int pos)
{
    if (curMode == OutMode::Global) consumer.flush (out, pos);
    else if (curMode == OutMode::Local) flushLocal (out, pos);
}

void AbleChordProcessor::flushLocal (mp::EventList& out, int pos)
{
    for (int n = 0; n < 128; ++n)
        if (localSounding[(size_t) n] > 0)
        {
            out.addEvent (juce::MidiMessage::noteOff (localSounding[(size_t) n], n), pos);
            localSounding[(size_t) n] = 0;
        }
}

void AbleChordProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear();

    if (wasBypassed)
    {
        engine.reset();
        wasBypassed = false;
    }

    mp::HostTime t;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            t.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.hasPpq = true; }
        }
    }

    const int numSamples = audio.getNumSamples();
    auto& bus = ac::GlobalBus::get();
    const auto round = bus.roundFor (numSamples / sampleRate);

    // Local engine: a stored macro preset overrides the controls (and the Multi pattern) as soon
    // as the macros hit it.
    const auto* preset = presets.lookup (currentMacroKey());
    const mp::Settings settings = preset != nullptr ? preset->settings : readSettings();
    const pt::Compiled* pat = preset != nullptr ? preset->pattern.get() : patternLive.load (std::memory_order_acquire);
    localBuf.clear();
    if (settings.multi != curMulti) // switching engines: release what the other one left sounding
    {
        if (settings.multi) engine.flushInto (localBuf, 0);
        else player.flushInto (localBuf, 0);
        curMulti = settings.multi;
        handOverInput (curMulti, settings, t, pat); // keys already down keep working in the new engine
    }
    if (settings.multi)
        player.process (midi, localBuf, numSamples, settings, mp::PulseEngine::stepSamplesFor (settings, t, sampleRate), pat, t);
    else
        engine.processInto (midi, localBuf, numSamples, settings, t);
    trackInput (midi, numSamples);

    // Contribute to the registered global track.
    updateMembership (true);
    if (curRegTrack > 0 && ! localBuf.isEmpty())
        bus.track (curRegTrack).publish (round, busId, curLayer, localBuf);

    // Output: local notes, the layered merge of a global track (one block late), or nothing
    // (Off: the plugin only feeds its registered track).
    const auto mode = (OutMode) juce::jlimit (0, 2, (int) prm.outMode->load());
    const int outTrack = (int) prm.outTrack->load();
    outBuf.clear();
    if (mode != curMode || (mode == OutMode::Global && outTrack != curOutTrack))
    {
        flushOutput (outBuf, 0); // release whatever the previous output left sounding
        curMode = mode;
        curOutTrack = outTrack;
    }
    if (mode == OutMode::Global)
        consumer.consume (bus.track (outTrack), round, numSamples, outBuf);
    else if (mode == OutMode::Local)
    {
        trackLocal (localBuf);
        outBuf.addEvents (localBuf);
    }
    midi.clear(); // input already consumed; the host's buffer now carries our output
    outBuf.writeTo (midi);

    uiRunning = curMulti ? player.isRunning() : engine.isRunning();
    uiLastNote = curMulti ? player.lastInputNote() : engine.lastInputNote();
    uiPatternStep = curMulti ? player.currentStep() : -1;
    uiBpm = t.bpm;
}

void AbleChordProcessor::processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    audio.clear();
    if (! wasBypassed)
    {
        // flush sounding notes once, leave the global track, then pass input through untouched
        localBuf.clear();
        flushOutput (localBuf, 0);
        curMode = OutMode::Local;
        updateMembership (false);
        engine.reset();
        player.reset();
        localBuf.writeTo (midi);
        wasBypassed = true;
    }
}

void AbleChordProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("keys", keysToString(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->addChildElement (presets.toXml().release());
        xml->addChildElement (pattern.toXml().release());
        auto* layouts = xml->createNewChildElement ("Layouts");
        for (auto& l : customLayouts) layouts->addChildElement (ac::layoutToXml (l).release());
        copyXmlToBinary (*xml, dest);
    }
}

void AbleChordProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            presets.fromXml (xml->getChildByName ("Presets"));
            xml->deleteAllChildElementsWithTagName ("Presets");
            {
                pt::Pattern loaded;
                loaded.fromXml (xml->getChildByName ("Pattern"));
                setPattern (loaded);
                xml->deleteAllChildElementsWithTagName ("Pattern");
            }
            customLayouts.clear();
            if (auto* layouts = xml->getChildByName ("Layouts"))
                for (auto* e : layouts->getChildWithTagNameIterator ("Layout"))
                    if ((int) customLayouts.size() < ac::kMaxCustom) customLayouts.push_back (ac::layoutFromXml (*e));
            xml->deleteAllChildElementsWithTagName ("Layouts");
            auto state = juce::ValueTree::fromXml (*xml);
            if (state.hasProperty ("keys"))
                keysFromString (state["keys"].toString());
            apvts.replaceState (state);
            ac::GlobalBus::get().setName (busId, getPluginName());
            lastTimerKey = currentMacroKey(); // loaded controls already match; don't re-apply
            patternSyncedVersion = patternVersion.load();
            ++presetsVersion;
        }
}

juce::AudioProcessorEditor* AbleChordProcessor::createEditor() { return new AbleChordEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AbleChordProcessor(); }
