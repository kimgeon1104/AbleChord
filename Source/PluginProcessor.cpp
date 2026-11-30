#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
float raw (const APVTS& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
} // namespace

AbleChordProcessor::AbleChordProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // State tag and PLUGIN_CODE (MPls) are kept from the MidiPulse era so saved sets still load.
      apvts (*this, nullptr, "MidiPulse", createLayout())
{
    for (auto& k : keyVel) k = 0;
    keyVel[mp::kRootNote] = 100; // default: C2 selected (= input note itself in Relative mode)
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
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "defaultVel", 1 }, "Default Velocity", 1, 127, 100));
    return l;
}

mp::Settings AbleChordProcessor::readSettings() const
{
    mp::Settings s;
    s.mode = (mp::Mode) (int) raw (apvts, "mode");
    s.fireOnRelease = raw (apvts, "fireOnRelease") > 0.5f;
    s.latch = raw (apvts, "latch") > 0.5f;
    s.pitchMode = (mp::PitchMode) (int) raw (apvts, "pitchMode");
    s.velWeight = raw (apvts, "velWeight") / 100.0f;
    s.sync = raw (apvts, "sync") > 0.5f;
    s.division = (int) raw (apvts, "division");
    s.rateHz = raw (apvts, "rateHz");
    s.gate = raw (apvts, "gate") / 100.0f;
    s.channel = (int) raw (apvts, "channel");
    s.thru = raw (apvts, "thru") > 0.5f;
    s.retrigger = raw (apvts, "retrigger") > 0.5f;
    s.runWhenStopped = raw (apvts, "runStopped") > 0.5f;
    for (int n = 0; n < mp::kNumKeys; ++n)
        s.keyVel[(size_t) n] = (juce::uint8) keyVel[(size_t) n].load (std::memory_order_relaxed);
    return s;
}

void AbleChordProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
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

    engine.process (midi, audio.getNumSamples(), readSettings(), t);

    uiRunning = engine.isRunning();
    uiLastNote = engine.lastInputNote();
    uiBpm = t.bpm;
}

void AbleChordProcessor::processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    audio.clear();
    if (! wasBypassed)
    {
        // flush sounding notes once, then pass input through untouched
        juce::MidiBuffer dummy;
        engine.allNotesOff();
        engine.process (dummy, 1, readSettings(), {});
        for (const auto m : dummy)
            if (m.getMessage().isNoteOff())
                midi.addEvent (m.getMessage(), 0);
        wasBypassed = true;
    }
}

void AbleChordProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("keys", keysToString(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void AbleChordProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            if (state.hasProperty ("keys"))
                keysFromString (state["keys"].toString());
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* AbleChordProcessor::createEditor() { return new AbleChordEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AbleChordProcessor(); }
