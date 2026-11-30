// Offline tests for mp::PulseEngine: feeds blocks of MIDI and checks the output timing.
#include "PulseEngine.h"
#include "KeyModel.h"
#include "LaunchpadGrid.h"
#include <cstdio>

namespace
{
int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}

struct Ev { long long t; bool on; int note; int vel; };

constexpr double SR = 48000.0;
constexpr int BS = 512;

// Runs `blocks` blocks; `input(blockStart)` supplies input events per block.
template <typename InputFn>
std::vector<Ev> run (mp::PulseEngine& e, const mp::Settings& s, int blocks, InputFn input, mp::HostTime t = {})
{
    std::vector<Ev> out;
    const double ppqPerBlock = t.bpm / 60.0 / SR * BS;
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer mb;
        input ((long long) b * BS, mb);
        e.process (mb, BS, s, t);
        for (const auto m : mb)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) out.push_back ({ (long long) b * BS + m.samplePosition, true, msg.getNoteNumber(), msg.getVelocity() });
            else if (msg.isNoteOff()) out.push_back ({ (long long) b * BS + m.samplePosition, false, msg.getNoteNumber(), 0 });
        }
        if (t.playing) t.ppq += ppqPerBlock;
    }
    return out;
}

// Helper: inject note on/off at absolute sample times.
auto keys (std::vector<Ev> evs)
{
    return [evs] (long long start, juce::MidiBuffer& mb) {
        for (auto& e : evs)
            if (e.t >= start && e.t < start + BS)
                mb.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel)
                                  : juce::MidiMessage::noteOff (1, e.note),
                             (int) (e.t - start));
    };
}

std::vector<Ev> ons (const std::vector<Ev>& v) { std::vector<Ev> r; for (auto& e : v) if (e.on) r.push_back (e); return r; }

mp::Settings base()
{
    mp::Settings s;
    s.keyVel[60] = 100; // single key C3
    s.sync = false;
    s.rateHz = 10.0; // 4800-sample period
    s.gate = 0.5f;
    return s;
}
} // namespace

int main()
{
    // 1) Hold: fires while held, stops after release.
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base();
        auto out = run (e, s, 100, keys ({ { 1000, true, 50, 127 }, { 1000 + 4800 * 3 + 10, false, 50, 0 } }));
        auto on = ons (out);
        check (on.size() == 4, "Hold: 4 hits for ~3 periods held (incl. retrigger)");
        check (! on.empty() && on[0].t == 1000 && on[0].note == 60 && on[0].vel == 100, "Hold: first hit at key press, fixed pitch/vel");
        check (on.size() >= 2 && on[1].t - on[0].t == 4800, "Hold: free-rate period 4800 samples @10Hz");
        int offs = 0; for (auto& x : out) offs += ! x.on;
        check (offs == (int) on.size(), "Hold: every note-on gets a note-off");
    }
    // 2) Chord + velocity weight + relative pitch
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.keyVel = {}; s.keyVel[48] = 100; s.keyVel[52] = 80; s.keyVel[55] = 60; // C2 E2 G2 = 0,+4,+7
        s.pitchMode = mp::PitchMode::Relative; s.velWeight = 1.0f;
        auto on = ons (run (e, s, 4, keys ({ { 0, true, 62, 64 } })));
        check (on.size() == 3, "Multi-key: 3 notes at once");
        check (on.size() == 3 && on[0].note == 62 && on[1].note == 66 && on[2].note == 69, "Relative (ref C2): D chord from input D");
        check (on.size() == 3 && on[0].vel == 50 && on[1].vel == 40, "Vel weight 100%: key vel * input/127");
    }
    // 2b) Relative with negative offset, and Relative before any input uses C2 as the input
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.keyVel = {}; s.keyVel[48] = 100; s.keyVel[36] = 90; // 0 and -12
        s.pitchMode = mp::PitchMode::Relative; s.mode = mp::Mode::Always;
        auto on = ons (run (e, s, 2, keys ({})));
        check (on.size() == 2 && on[0].note == 36 && on[1].note == 48, "Relative w/o input: base C2 -> C1 + C2");
    }
    // 2c) Absolute: input pitch ignored, per-key velocities kept, extreme keys C-2 and G8
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.keyVel = {}; s.keyVel[0] = 10; s.keyVel[127] = 127; s.keyVel[61] = 77;
        auto on = ons (run (e, s, 2, keys ({ { 0, true, 90, 30 } })));
        check (on.size() == 3 && on[0].note == 0 && on[0].vel == 10 && on[1].note == 61 && on[1].vel == 77
                   && on[2].note == 127 && on[2].vel == 127,
               "Absolute: C-2, C#3, G8 with their own velocities");
    }
    // 3) Always: outputs without any input
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.mode = mp::Mode::Always;
        auto on = ons (run (e, s, 19, keys ({})));
        check (on.size() == 3, "Always: fires with no input (3 hits in ~2 periods)");
    }
    // 4) Release: latch until next input
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.mode = mp::Mode::Release; s.latch = true; s.fireOnRelease = false;
        auto on = ons (run (e, s, 60, keys ({ { 0, true, 60, 100 }, { 100, false, 60, 0 } })));
        check (on.size() >= 6, "Release+Latch: keeps firing after key up");
    }
    // 5) Release: fire-on-release one-shot
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.mode = mp::Mode::Release; s.latch = false; s.fireOnRelease = true;
        auto on = ons (run (e, s, 60, keys ({ { 0, true, 60, 100 }, { 20000, false, 60, 0 } })));
        check (on.size() == 1 && on[0].t == 20000, "Release one-shot: single hit exactly at key up");
    }
    // 6) Release: fire on release + latch, stopped by the next press
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.mode = mp::Mode::Release; s.latch = true; s.fireOnRelease = true;
        auto on = ons (run (e, s, 80, keys ({ { 0, true, 60, 100 }, { 1000, false, 60, 0 }, { 1000 + 4800 * 4 + 5, true, 60, 100 } })));
        check (on.size() == 5 && on[0].t == 1000, "Release+FireOnRelease+Latch: runs from key up until next press");
    }
    // 7) Tempo sync: 1/16 at 120 BPM = 6000 samples, aligned to the grid
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.mode = mp::Mode::Always; s.sync = true; s.division = 10; s.retrigger = false;
        mp::HostTime t; t.bpm = 120.0; t.playing = true; t.hasPpq = true; t.ppq = 0.1; // start just past a grid line
        auto on = ons (run (e, s, 60, keys ({}), t));
        // 0.1 qn = 2400 samples; next 1/16 boundary at 0.25 qn -> 3600 samples from start
        check (! on.empty() && on[0].t == 3600, "Sync: first hit lands on the 1/16 grid");
        check (on.size() >= 3 && on[1].t - on[0].t == 6000 && on[2].t - on[1].t == 6000, "Sync: 1/16 @120BPM = 6000 samples");
    }
    // 8) Sync retrigger does not double-fire right before a grid line
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.sync = true; s.division = 10;
        mp::HostTime t; t.bpm = 120.0; t.playing = true; t.hasPpq = true; t.ppq = 0.0;
        auto on = ons (run (e, s, 30, keys ({ { 5000, true, 60, 100 } }), t));
        check (on.size() >= 2 && on[0].t == 5000 && on[1].t == 12000, "Sync retrigger: grid hit 1000 samples later is skipped");
    }
    // 9) Gate length
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.gate = 0.25f;
        auto out = run (e, s, 10, keys ({ { 0, true, 60, 100 } }));
        long long offT = -1; for (auto& x : out) if (! x.on) { offT = x.t; break; }
        check (offT >= 1195 && offT <= 1201, "Gate 25% of 4800 = ~1200 samples");
    }
    // 10) Keyboard velocity editing (KeyModel)
    {
        int vel[128] = {};
        juce::String typed;
        KeyModel m;
        m.getVel = [&] (int n) { return vel[n]; };
        m.setVel = [&] (int n, int v) { vel[n] = v; };
        m.getDefaultVel = [] { return 100; };
        m.onDigit = [&] (juce::juce_wchar c) { typed += juce::String::charToString (c); };
        using KP = juce::KeyPress;
        m.select (48); m.select (52); m.select (55);
        check (m.focused == 55 && vel[52] == 100, "KeyModel: select sets default vel and focuses");
        m.handleKey (KP (KP::upKey));
        m.handleKey (KP (KP::downKey, juce::ModifierKeys::shiftModifier, 0));
        check (vel[55] == 91, "KeyModel: Up +1, Shift+Down -10");
        for (int i = 0; i < 20; ++i) m.handleKey (KP (KP::upKey, juce::ModifierKeys::shiftModifier, 0));
        check (vel[55] == 127, "KeyModel: velocity clamps at 127");
        m.handleKey (KP (KP::rightKey));
        check (m.focused == 48, "KeyModel: Right wraps to first selected key");
        m.handleKey (KP (KP::leftKey));
        check (m.focused == 55, "KeyModel: Left wraps to last selected key");
        m.handleKey (KP ('7', {}, '7'));
        check (typed == "7", "KeyModel: digit opens velocity entry");
        m.handleKey (KP (KP::deleteKey));
        check (vel[55] == 0 && m.focused == 52, "KeyModel: Delete removes key, focus moves to neighbour");
    }
    // 11) Launchpad layouts
    {
        using L = LaunchpadGrid::Layout;
        check (LaunchpadGrid::noteFor (L::Session, 0, 0) == 11 && LaunchpadGrid::noteFor (L::Session, 7, 7) == 88
                   && LaunchpadGrid::noteFor (L::Session, 8, 3) == 49,
               "Launchpad Session: 11 bottom-left, 88 top-right, scene x9");
        check (LaunchpadGrid::noteFor (L::Drum, 0, 0) == 36 && LaunchpadGrid::noteFor (L::Drum, 3, 7) == 67
                   && LaunchpadGrid::noteFor (L::Drum, 4, 0) == 68 && LaunchpadGrid::noteFor (L::Drum, 7, 7) == 99,
               "Launchpad User 1: 36..67 left half, 68..99 right half");
    }

    std::printf ("\n%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
