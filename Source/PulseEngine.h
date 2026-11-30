#pragma once
// AbleChord timing/trigger engine. Header-only, depends only on juce_audio_basics,
// so the console test can drive it without a host.

#include <juce_audio_basics/juce_audio_basics.h>
#include "EventList.h"
#include <array>
#include <cmath>
#include <vector>

namespace mp
{
constexpr int kNumKeys = 128;  // C-2 .. G8 (Ableton naming)
constexpr int kRootNote = 48;  // C2: reference for Relative mode (selected key - C2 = transpose)

enum class Mode { Hold = 0, Release = 1, Always = 2 };
enum class PitchMode { Absolute = 0, Relative = 1 };

// Note value in quarter notes for each sync division choice.
inline const juce::StringArray& divisionNames()
{
    static const juce::StringArray n { "1/1", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8",
                                       "1/8T", "1/16.", "1/16", "1/16T", "1/32", "1/32T", "1/64" };
    return n;
}
inline double divisionQuarters(int idx)
{
    static const double q[] = { 4.0, 2.0, 4.0 / 3.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5,
                                1.0 / 3.0, 0.375, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625 };
    return q[juce::jlimit(0, (int) std::size(q) - 1, idx)];
}

struct Settings
{
    Mode mode = Mode::Hold;
    bool fireOnRelease = false; // Release mode: start output when the key is released
    bool latch = true;          // Release mode: keep running until the next input
    PitchMode pitchMode = PitchMode::Absolute;
    float velWeight = 0.0f;     // 0 = fixed key velocity, 1 = key velocity scaled by input velocity
    bool sync = true;
    int division = 10;          // 1/16
    double rateHz = 8.0;
    float gate = 0.5f;          // fraction of the step
    int channel = 1;
    bool thru = false;
    bool retrigger = true;      // fire immediately when output starts
    bool runWhenStopped = true; // synced mode with transport stopped: free-run at host tempo
    bool ledHold = false;       // repeats of an unchanged note keep sounding (no off/on), e.g. steady Launchpad LEDs
    bool multi = false;         // play the Multi pattern instead of the plain trigger modes
    bool polyInput = true;      // every held input key counts (Relative chords, one pattern voice per key)
    int patSync = 0;            // Multi start: 0 = on press, 1 = next grid step, 2 = locked to the song position
    bool shortTap = false;      // a press that ends before its first hit still plays one hit
    std::array<juce::uint8, kNumKeys> keyVel {}; // 0 = key not selected, else its velocity

    bool operator== (const Settings& o) const
    {
        return mode == o.mode && fireOnRelease == o.fireOnRelease && latch == o.latch && pitchMode == o.pitchMode
               && std::abs (velWeight - o.velWeight) < 1.0e-4f && sync == o.sync && division == o.division
               && std::abs (rateHz - o.rateHz) < 1.0e-3 && std::abs (gate - o.gate) < 1.0e-4f && channel == o.channel
               && thru == o.thru && retrigger == o.retrigger && runWhenStopped == o.runWhenStopped && ledHold == o.ledHold
               && multi == o.multi && polyInput == o.polyInput && patSync == o.patSync && shortTap == o.shortTap
               && keyVel == o.keyVel;
    }
    bool operator!= (const Settings& o) const { return ! (*this == o); }
};

struct HostTime
{
    double bpm = 120.0;
    bool playing = false;
    bool hasPpq = false;
    double ppq = 0.0; // position at block start, in quarter notes
};

class PulseEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate > 0 ? sampleRate : 44100.0;
        held.reserve (kNumKeys);    // never grow on the audio thread
        chord.reserve (kNumKeys);
        active.reserve (kNumKeys * 2);
        reset();
    }

    void reset()
    {
        held.clear();
        active.clear();
        running = false;
        pressPending = false;
        freeCountdown = 0.0;
        lastGridIdx = std::numeric_limits<long long>::min();
        samplesSinceFire = 1e18;
        expectedPpq = -1.0;
        pendingAllOff = false;
    }

    // Schedule note-offs for everything currently sounding (used on bypass / state change).
    void allNotesOff() { pendingAllOff = true; }

    bool isRunning() const { return running; }

    // Samples per step for the clock settings (shared with the Multi pattern player).
    static double stepSamplesFor (const Settings& s, const HostTime& t, double sampleRate)
    {
        return s.sync ? (60.0 / juce::jmax (1.0, t.bpm)) * divisionQuarters (s.division) * sampleRate
                      : sampleRate / juce::jlimit (0.01, 1000.0, s.rateHz);
    }

    // Feed an input event outside the normal block loop (used to hand held keys over when
    // switching back from Multi). Anything it triggers is written at `pos`.
    void inject (const juce::MidiMessage& m, const Settings& s, const HostTime& t, EventList& out, int pos)
    {
        handleInput (m, pos, s, stepSamplesFor (s, t, sr), out);
    }

    // Note-offs for everything sounding, then reset (used when switching to Multi).
    void flushInto (EventList& out, int pos)
    {
        for (auto& a : active) out.addEvent (juce::MidiMessage::noteOff (a.channel, a.note), pos);
        reset();
    }
    int lastInputNote() const { return lastNote; }

    // In-place convenience (tests): replaces `midi` with the engine output.
    void process (juce::MidiBuffer& midi, int numSamples, const Settings& s, const HostTime& t)
    {
        scratchOut.clear();
        processInto (midi, scratchOut, numSamples, s, t);
        midi.clear();
        scratchOut.writeTo (midi);
    }

    // Real-time path: reads `midi`, appends the engine output to `out` (no allocation as long as
    // `out` has room, which the caller guarantees by preallocating it).
    void processInto (const juce::MidiBuffer& midi, EventList& out, int numSamples, const Settings& s, const HostTime& t)
    {

        if (pendingAllOff)
        {
            for (auto& a : active)
                out.addEvent (juce::MidiMessage::noteOff (a.channel, a.note), 0);
            active.clear();
            pendingAllOff = false;
        }

        const double q = divisionQuarters (s.division);
        const bool gridMode = s.sync && t.playing && t.hasPpq;
        const double ppqPerSample = t.bpm / 60.0 / sr;
        const double stepSamples = s.sync ? (60.0 / juce::jmax (1.0, t.bpm)) * q * sr
                                          : sr / juce::jlimit (0.01, 1000.0, s.rateHz);
        const bool clockAllowed = ! s.sync || t.playing || s.runWhenStopped;

        // Keep the run state consistent with the mode (the user may switch modes live).
        if (s.mode == Mode::Always && ! running)
            setRunning (true, 0, s, stepSamples, out);
        else if (s.mode == Mode::Hold && held.empty() && running)
            running = false;
        else if (s.mode == Mode::Hold && ! held.empty() && ! running)
            setRunning (true, 0, s, stepSamples, out);

        // Transport jump/start: re-arm the grid so the boundary we land on fires.
        if (gridMode && (expectedPpq < 0.0 || std::abs (t.ppq - expectedPpq) > 1.0e-3 + ppqPerSample * 4))
            lastGridIdx = (long long) std::ceil (t.ppq / q - 1.0e-9) - 1;
        if (! gridMode)
            lastGridIdx = std::numeric_limits<long long>::min();

        auto it = midi.cbegin();
        const auto end = midi.cend();

        for (int i = 0; i < numSamples; ++i)
        {
            // 1) input events at this sample
            while (it != end && (*it).samplePosition <= i)
            {
                const auto msg = (*it).getMessage();
                if (s.thru)
                    out.addEvent (msg, i);
                handleInput (msg, i, s, stepSamples, out);
                ++it;
            }

            // 2) pending note-offs
            for (size_t k = 0; k < active.size();)
            {
                if (--active[k].remaining <= 0)
                {
                    out.addEvent (juce::MidiMessage::noteOff (active[k].channel, active[k].note), i);
                    active.erase (active.begin() + (long) k);
                }
                else
                    ++k;
            }

            // 3) clock
            bool tick = false;
            if (gridMode)
            {
                const double ppqHere = t.ppq + i * ppqPerSample;
                const auto idx = (long long) std::floor (ppqHere / q + 1.0e-9);
                if (idx != lastGridIdx)
                {
                    lastGridIdx = idx;
                    tick = true;
                }
            }
            else if (clockAllowed)
            {
                if (freeCountdown <= 0.0)
                {
                    freeCountdown += stepSamples;
                    if (freeCountdown <= 0.0) freeCountdown = stepSamples;
                    tick = true;
                }
                freeCountdown -= 1.0;
            }

            // A retrigger / poly-join just fired: swallow a tick that lands right after it, on the
            // grid or on the free clock, so a note is never hit twice within half a step.
            if (tick && running && clockAllowed && ! (samplesSinceFire < stepSamples * 0.5))
                fire (i, s, stepSamples, out);

            samplesSinceFire += 1.0;
        }

        // Remaining events beyond numSamples (shouldn't happen) still get processed.
        for (; it != end; ++it)
        {
            const auto msg = (*it).getMessage();
            if (s.thru) out.addEvent (msg, numSamples - 1);
            handleInput (msg, numSamples - 1, s, stepSamples, out);
        }

        expectedPpq = gridMode ? t.ppq + numSamples * ppqPerSample : -1.0;
    }

private:
    struct Held { int note; int vel; };
    struct Active { int note; int channel; int vel; long long remaining; };

    void handleInput (const juce::MidiMessage& m, int pos, const Settings& s, double stepSamples, EventList& out)
    {
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            removeHeld (n);
            held.push_back ({ n, m.getVelocity() });
            chord.assign (held.begin(), held.end()); // capacity reserved: no allocation
            lastNote = n;
            lastVel = m.getVelocity();
            pressPending = true; // cleared by the next hit
            const bool wasRunning = running;
            onNoteOn (pos, s, stepSamples, out);
            // Poly input: a key added while running joins at once instead of at the next step.
            if (wasRunning && running && s.polyInput && s.pitchMode == PitchMode::Relative)
                fire (pos, s, stepSamples, out);
        }
        else if (m.isNoteOff())
        {
            removeHeld (m.getNoteNumber());
            if (! held.empty())
            {
                lastNote = held.back().note; // last-note priority
                lastVel = held.back().vel;
                chord.assign (held.begin(), held.end()); // released keys leave the chord
            }
            if (held.empty())
                onAllReleased (pos, s, stepSamples, out);
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            held.clear();
            setRunning (false, pos, s, stepSamples, out);
        }
    }

    void onNoteOn (int pos, const Settings& s, double stepSamples, EventList& out)
    {
        switch (s.mode)
        {
            case Mode::Hold:
                setRunning (true, pos, s, stepSamples, out);
                break;
            case Mode::Release:
                if (s.fireOnRelease)
                    setRunning (false, pos, s, stepSamples, out); // the next input stops the latched output
                else
                    setRunning (true, pos, s, stepSamples, out);
                break;
            case Mode::Always:
                running = true;
                break;
        }
    }

    void onAllReleased (int pos, const Settings& s, double stepSamples, EventList& out)
    {
        switch (s.mode)
        {
            case Mode::Hold:
                if (s.shortTap && pressPending && running) fire (pos, s, stepSamples, out); // tap ended before its first hit
                setRunning (false, pos, s, stepSamples, out);
                break;
            case Mode::Release:
                if (s.fireOnRelease)
                {
                    if (s.latch) setRunning (true, pos, s, stepSamples, out);
                    else         fire (pos, s, stepSamples, out); // one shot on release
                }
                else if (! s.latch)
                {
                    if (s.shortTap && pressPending && running) fire (pos, s, stepSamples, out);
                    setRunning (false, pos, s, stepSamples, out); // behaves like Hold
                }
                break; // latch && !fireOnRelease: keep going until next input
            case Mode::Always:
                break;
        }
    }

    void setRunning (bool shouldRun, int pos, const Settings& s, double stepSamples, EventList& out)
    {
        if (shouldRun == running)
            return;
        running = shouldRun;
        if (running)
        {
            freeCountdown = stepSamples; // free-running phase restarts on each start
            if (s.retrigger)
                fire (pos, s, stepSamples, out);
            else if (! s.sync)
                freeCountdown = 0.0; // fire on the next sample anyway in free mode
        }
    }

    void fire (int pos, const Settings& s, double stepSamples, EventList& out)
    {
        const float gate = juce::jlimit (0.01f, 1.0f, s.gate);
        auto gateSamples = (long long) juce::jmax (1.0, stepSamples * gate - 1.0);
        // LED hold at full gate: let each note outlive the step so the next hit can extend it
        // instead of re-sending it. It still ends half a step after the last hit.
        // LED hold, or a second hit at the very same sample: unchanged notes are kept, not re-sent
        const bool tie = s.ledHold || samplesSinceFire < 1.0;
        if (tie && gate >= 0.995f)
            gateSamples = (long long) (stepSamples * 1.5) + 1;

        const int ch = juce::jlimit (1, 16, s.channel);
        // What this hit should sound: velocity per note (0 = not part of it).
        std::array<juce::uint8, 128> want {};
        auto addInput = [&] (int inNote, int inVel) {
            const float sc = 1.0f - s.velWeight + s.velWeight * (inVel / 127.0f);
            for (int k = 0; k < kNumKeys; ++k)
            {
                const int keyVel = s.keyVel[(size_t) k];
                if (keyVel == 0) continue;
                // Absolute: the selected key itself. Relative: input note shifted by (key - C2).
                const int note = s.pitchMode == PitchMode::Relative ? inNote + (k - kRootNote) : k;
                if (note < 0 || note > 127) continue;
                const auto v = (juce::uint8) juce::jlimit (1, 127, (int) std::lround (keyVel * sc));
                want[(size_t) note] = juce::jmax (want[(size_t) note], v); // overlapping inputs: loudest wins
            }
        };
        // Poly input + Relative: every held key (or the last chord, when latched) is an input.
        const auto& inputs = held.empty() ? chord : held;
        if (s.polyInput && s.pitchMode == PitchMode::Relative && ! inputs.empty())
            for (auto& h : inputs) addInput (h.note, h.vel);
        else
            addInput (lastNote, lastVel);

        // Notes still sounding: with LED hold an unchanged note is kept (just extended);
        // anything else is cut so repeated pitches never overlap.
        std::array<bool, 128> kept {};
        for (size_t i = 0; i < active.size();)
        {
            auto& a = active[i];
            if (tie && want[(size_t) a.note] == a.vel && a.channel == ch)
            {
                a.remaining = gateSamples;
                kept[(size_t) a.note] = true;
                ++i;
            }
            else
            {
                out.addEvent (juce::MidiMessage::noteOff (a.channel, a.note), pos);
                active.erase (active.begin() + (long) i);
            }
        }

        for (int note = 0; note < 128; ++note)
        {
            if (want[(size_t) note] == 0 || kept[(size_t) note]) continue;
            out.addEvent (juce::MidiMessage::noteOn (ch, note, want[(size_t) note]), pos);
            active.push_back ({ note, ch, want[(size_t) note], gateSamples });
        }
        samplesSinceFire = 0.0;
        pressPending = false;
    }

    void removeHeld (int n)
    {
        for (size_t k = 0; k < held.size(); ++k)
            if (held[k].note == n) { held.erase (held.begin() + (long) k); return; }
    }

    double sr = 44100.0;
    EventList scratchOut;
    std::vector<Held> held;
    std::vector<Held> chord; // keys held together most recently (kept after release for latch / one-shot)
    std::vector<Active> active;
    int lastNote = kRootNote, lastVel = 100;
    bool running = false;
    bool pressPending = false; // a key went down and no hit has happened since
    bool pendingAllOff = false;
    double freeCountdown = 0.0;
    double samplesSinceFire = 1e18;
    long long lastGridIdx = std::numeric_limits<long long>::min();
    double expectedPpq = -1.0;
};
} // namespace mp
