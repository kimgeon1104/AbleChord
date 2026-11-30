#pragma once
// AbleChord timing/trigger engine. Header-only, depends only on juce_audio_basics,
// so the console test can drive it without a host.

#include <juce_audio_basics/juce_audio_basics.h>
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
    std::array<juce::uint8, kNumKeys> keyVel {}; // 0 = key not selected, else its velocity

    bool operator== (const Settings& o) const
    {
        return mode == o.mode && fireOnRelease == o.fireOnRelease && latch == o.latch && pitchMode == o.pitchMode
               && std::abs (velWeight - o.velWeight) < 1.0e-4f && sync == o.sync && division == o.division
               && std::abs (rateHz - o.rateHz) < 1.0e-3 && std::abs (gate - o.gate) < 1.0e-4f && channel == o.channel
               && thru == o.thru && retrigger == o.retrigger && runWhenStopped == o.runWhenStopped && keyVel == o.keyVel;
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
        active.reserve (kNumKeys * 2);
        scratchOut.ensureSize (16384);
        reset();
    }

    void reset()
    {
        held.clear();
        active.clear();
        running = false;
        freeCountdown = 0.0;
        lastGridIdx = std::numeric_limits<long long>::min();
        samplesSinceFire = 1e18;
        expectedPpq = -1.0;
        pendingAllOff = false;
    }

    // Schedule note-offs for everything currently sounding (used on bypass / state change).
    void allNotesOff() { pendingAllOff = true; }

    bool isRunning() const { return running; }
    int lastInputNote() const { return lastNote; }

    // In-place convenience (tests): replaces `midi` with the engine output.
    void process (juce::MidiBuffer& midi, int numSamples, const Settings& s, const HostTime& t)
    {
        scratchOut.clear();
        processInto (midi, scratchOut, numSamples, s, t);
        midi.swapWith (scratchOut);
    }

    // Real-time path: reads `midi`, appends the engine output to `out` (no allocation as long as
    // `out` has room, which the caller guarantees by preallocating it).
    void processInto (const juce::MidiBuffer& midi, juce::MidiBuffer& out, int numSamples, const Settings& s, const HostTime& t)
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

            // A retrigger just fired: swallow a grid tick that lands right after it.
            if (tick && running && clockAllowed && ! (gridMode && samplesSinceFire < stepSamples * 0.5))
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
    struct Active { int note; int channel; long long remaining; };

    void handleInput (const juce::MidiMessage& m, int pos, const Settings& s, double stepSamples, juce::MidiBuffer& out)
    {
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber();
            removeHeld (n);
            held.push_back ({ n, m.getVelocity() });
            lastNote = n;
            lastVel = m.getVelocity();
            onNoteOn (pos, s, stepSamples, out);
        }
        else if (m.isNoteOff())
        {
            removeHeld (m.getNoteNumber());
            if (! held.empty())
            {
                lastNote = held.back().note; // last-note priority
                lastVel = held.back().vel;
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

    void onNoteOn (int pos, const Settings& s, double stepSamples, juce::MidiBuffer& out)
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

    void onAllReleased (int pos, const Settings& s, double stepSamples, juce::MidiBuffer& out)
    {
        switch (s.mode)
        {
            case Mode::Hold:
                setRunning (false, pos, s, stepSamples, out);
                break;
            case Mode::Release:
                if (s.fireOnRelease)
                {
                    if (s.latch) setRunning (true, pos, s, stepSamples, out);
                    else         fire (pos, s, stepSamples, out); // one shot on release
                }
                else if (! s.latch)
                    setRunning (false, pos, s, stepSamples, out); // behaves like Hold
                break; // latch && !fireOnRelease: keep going until next input
            case Mode::Always:
                break;
        }
    }

    void setRunning (bool shouldRun, int pos, const Settings& s, double stepSamples, juce::MidiBuffer& out)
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

    void fire (int pos, const Settings& s, double stepSamples, juce::MidiBuffer& out)
    {
        // cut anything still sounding so repeated pitches never overlap
        for (auto& a : active)
            out.addEvent (juce::MidiMessage::noteOff (a.channel, a.note), pos);
        active.clear();

        const auto gateSamples = (long long) juce::jmax (1.0, stepSamples * juce::jlimit (0.01f, 1.0f, s.gate) - 1.0);
        const int ch = juce::jlimit (1, 16, s.channel);
        const float scale = 1.0f - s.velWeight + s.velWeight * (lastVel / 127.0f);

        for (int k = 0; k < kNumKeys; ++k)
        {
            const int keyVel = s.keyVel[(size_t) k];
            if (keyVel == 0)
                continue;

            // Absolute: the selected key itself. Relative: input note shifted by (key - C2).
            const int note = s.pitchMode == PitchMode::Relative ? lastNote + (k - kRootNote) : k;
            if (note < 0 || note > 127)
                continue;

            bool dup = false;
            for (auto& a : active) dup |= (a.note == note);
            if (dup) continue;

            const int vel = juce::jlimit (1, 127, (int) std::lround (keyVel * scale));
            out.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) vel), pos);
            active.push_back ({ note, ch, gateSamples });
        }
        samplesSinceFire = 0.0;
    }

    void removeHeld (int n)
    {
        for (size_t k = 0; k < held.size(); ++k)
            if (held[k].note == n) { held.erase (held.begin() + (long) k); return; }
    }

    double sr = 44100.0;
    juce::MidiBuffer scratchOut;
    std::vector<Held> held;
    std::vector<Active> active;
    int lastNote = kRootNote, lastVel = 100;
    bool running = false;
    bool pendingAllOff = false;
    double freeCountdown = 0.0;
    double samplesSinceFire = 1e18;
    long long lastGridIdx = std::numeric_limits<long long>::min();
    double expectedPpq = -1.0;
};
} // namespace mp
