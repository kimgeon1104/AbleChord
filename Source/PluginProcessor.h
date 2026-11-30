#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PulseEngine.h"

class MidiPulseProcessor : public juce::AudioProcessor
{
public:
    MidiPulseProcessor();
    ~MidiPulseProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MidiPulse"; }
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

    // UI feedback (read from the message thread)
    std::atomic<bool> uiRunning { false };
    std::atomic<int> uiLastNote { mp::kRootNote };
    std::atomic<double> uiBpm { 120.0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    mp::Settings readSettings() const;
    juce::String keysToString() const;
    void keysFromString (const juce::String&);

    std::array<std::atomic<int>, mp::kNumKeys> keyVel;

    mp::PulseEngine engine;
    bool wasBypassed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiPulseProcessor)
};
