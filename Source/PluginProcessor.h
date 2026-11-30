#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PulseEngine.h"
#include "MacroPresets.h"
#include "TrackBus.h"
#include "LaunchpadLayouts.h"

class AbleChordProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    AbleChordProcessor();
    ~AbleChordProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AbleChord"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // Selected keys: velocity per MIDI note (0 = not selected). Not host parameters
    // (256 of them would flood Live's list); saved with the plugin state instead.
    void setKeyVel (int note, int vel);
    int getKeyVel (int note) const { return keyVel[(size_t) note].load(); }
    void clearKeys();
    std::atomic<int> keysVersion { 0 };

    // --- macro presets (message thread)
    juce::uint32 currentMacroKey() const;
    const ac::MacroPresets& getPresets() const { return presets; }
    void storePreset();                   // save current settings under the current macro combination
    void deletePreset();                  // remove the preset at the current combination
    void recallPreset (juce::uint32 key); // move the macros to a stored combination
    std::atomic<int> presetsVersion { 0 };

    // --- global tracks
    int getBusId() const { return busId; }
    juce::String getPluginName() const { return apvts.state.getProperty ("name", "AbleChord " + juce::String (busId)).toString(); }
    void setPluginName (const juce::String&);

    // UI feedback (read from the message thread)
    std::atomic<bool> uiRunning { false };
    std::atomic<int> uiLastNote { mp::kRootNote };
    std::atomic<double> uiBpm { 120.0 };
    std::atomic<bool> uiPresetActive { false };
    std::atomic<int> uiPatternStep { -1 };

    // --- Multi pattern (message thread). Edits go through editPattern(), which republishes it
    // to the audio thread.
    const pt::Pattern& getPattern() const { return pattern; }
    void editPattern (const std::function<void (pt::Pattern&)>& fn);
    void setPattern (const pt::Pattern& p);
    std::atomic<int> patternVersion { 0 };

    // Custom Launchpad layouts (message thread only; saved with the plugin state).
    std::vector<ac::LpLayout> customLayouts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    mp::Settings readSettings() const;
    juce::String keysToString() const;
    void keysFromString (const juce::String&);

    void timerCallback() override;                // preset recall / auto-save
    void applySettings (const mp::Settings&);     // write a preset into the parameters
    void updateMembership (bool active);
    void trackLocal (const mp::EventList&);      // remember what the local output left sounding
    void flushLocal (mp::EventList&, int pos);
    void flushOutput (mp::EventList&, int pos);  // note-offs for the current output mode

    std::array<std::atomic<int>, mp::kNumKeys> keyVel;

    // Raw parameter values, looked up once: a lookup by string id builds a juce::String,
    // which allocates, so it must not happen on the audio thread.
    struct Params
    {
        std::atomic<float>* macro[4] {};
        std::atomic<float> *mode {}, *fireOnRelease {}, *latch {}, *pitchMode {}, *velWeight {}, *sync {}, *division {},
            *rateHz {}, *gate {}, *channel {}, *thru {}, *retrigger {}, *runStopped {}, *ledHold {}, *multi {}, *polyInput {}, *patSync {}, *shortTap {}, *regTrack {}, *layer {},
            *outMode {}, *outTrack {};
    } prm;

    mp::EventList localBuf;  // engine output (preallocated, linear-time appends)
    mp::EventList outBuf;    // what goes to the host this block

    mp::PulseEngine engine;
    pt::PatternPlayer player;
    bool curMulti = false;

    // Input keys as seen by the processor, so a switch between the plain engine and Multi
    // (e.g. a macro preset change arriving with the key press) can hand them over.
    std::array<juce::uint8, 128> inputHeld {}; // velocity, 0 = up
    int lastOnNote = -1, lastOnVel = 0;
    double samplesSinceOn = 1e12;
    void handOverInput (bool toMulti, const mp::Settings&, const mp::HostTime&, const pt::Compiled*);
    void trackInput (const juce::MidiBuffer&, int numSamples);

    pt::Pattern pattern;
    std::atomic<const pt::Compiled*> patternLive { nullptr };
    std::vector<std::shared_ptr<const pt::Compiled>> patternRetired; // keeps recent snapshots alive
    int patternSyncedVersion = 0;
    void publishPattern();
    bool wasBypassed = false;
    double sampleRate = 44100.0;

    ac::MacroPresets presets;
    juce::uint32 lastTimerKey = 0xffffffffu;

    const int busId = ac::GlobalBus::get().newId();
    ac::TrackConsumer consumer;
    int curRegTrack = 0, curLayer = 0, curOutTrack = 0;
    enum class OutMode { Local = 0, Global = 1, Off = 2 };
    OutMode curMode = OutMode::Local;
    std::array<juce::uint8, 128> localSounding {}; // channel of locally sounding note, 0 = off

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbleChordProcessor)
};
