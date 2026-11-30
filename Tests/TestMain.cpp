// Offline tests for mp::PulseEngine: feeds blocks of MIDI and checks the output timing.
#include "PulseEngine.h"
#include "KeyModel.h"
#include "LaunchpadGrid.h"
#include "LaunchpadLayouts.h"
#include "TrackBus.h"
#include "MacroPresets.h"
#include "Pattern.h"
#include "GifImport.h"
#include "LaunchpadPalette.h"
#include <cstdio>
#include <random>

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
    // 9b) LED hold: unchanged repeats are not re-sent; the note still ends after the input stops
    {
        mp::PulseEngine e; e.prepare (SR);
        auto s = base(); s.keyVel[64] = 90; s.gate = 1.0f; s.ledHold = true; // 4800-sample steps
        auto out = run (e, s, 60, keys ({ { 0, true, 50, 100 }, { 4800 * 4 + 10, false, 50, 0 } }));
        int ons = 0, offsWhileHeld = 0; long long lastOff = -1;
        for (auto& x : out)
        {
            if (x.on) ++ons;
            else if (x.t <= 4800 * 4) ++offsWhileHeld;
            else lastOff = x.t;
        }
        check (ons == 2 && offsWhileHeld == 0, "LED hold: 5 hits of a 2-note chord -> 2 note-ons, no off/on in between");
        check (lastOff > 4800 * 4 && lastOff < 4800 * 6, "LED hold: notes end ~1.5 steps after the last hit");

        mp::PulseEngine e2; e2.prepare (SR);
        auto s2 = base(); s2.gate = 1.0f; s2.ledHold = false;
        auto out2 = run (e2, s2, 20, keys ({ { 0, true, 50, 100 } }));
        int ons2 = 0; for (auto& x : out2) ons2 += x.on;
        check (ons2 >= 2, "LED hold off: every hit is re-sent (previous behaviour)");
    }
    // 9c) Multi pattern player
    {
        // 2 layers, step = 4800 samples (10 Hz free clock), length 4
        //   top    layer: note 60 vel 90, block at steps 1-2
        //   bottom layer: note 60 vel 10 + note 62 vel 20, block at steps 0-3
        auto makePattern = [] (pt::PlayMode mode, bool loop) {
            pt::Pattern p;
            p.length = 4; p.mode = mode; p.loop = loop;
            pt::Layer top, bottom;
            top.keyVel[60] = 90; top.fill (1, 2, top.newId());
            bottom.keyVel[60] = 10; bottom.keyVel[62] = 20; bottom.fill (0, 3, bottom.newId());
            p.layers = { top, bottom };
            return p;
        };
        auto play = [] (const pt::Pattern& p, std::vector<Ev> input, int blocks, bool ledHold = false) {
            auto c = pt::Compiled::from (p);
            pt::PatternPlayer pl; pl.prepare (SR);
            mp::Settings s; s.sync = false; s.rateHz = 10.0; s.multi = true; s.ledHold = ledHold;
            std::vector<Ev> out;
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer in, o;
                keys (input) ((long long) b * BS, in);
                pl.process (in, o, BS, s, 4800.0, c.get());
                for (const auto m : o)
                {
                    auto msg = m.getMessage();
                    if (msg.isNoteOn() || msg.isNoteOff())
                        out.push_back ({ (long long) b * BS + m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
                }
            }
            return out;
        };
        auto velAt = [] (const std::vector<Ev>& ev, int note, long long t) { // velocity sounding at time t (0 = off)
            int v = 0;
            for (auto& e : ev) if (e.note == note && e.t <= t) v = e.on ? e.vel : 0;
            return v;
        };

        // Hold: layered, then stops when released mid-pattern
        auto h = play (makePattern (pt::PlayMode::Hold, false), { { 0, true, 50, 100 }, { 4800 * 2 + 100, false, 50, 0 } }, 60);
        check (velAt (h, 60, 100) == 10 && velAt (h, 62, 100) == 20, "Multi Hold: step 0 plays the bottom layer");
        check (velAt (h, 60, 4800 + 100) == 90 && velAt (h, 62, 4800 + 100) == 20, "Multi: top layer wins on the shared pitch, other pitch stays");
        check (velAt (h, 60, 4800 * 2 + 200) == 0 && velAt (h, 62, 4800 * 2 + 200) == 0, "Multi Hold: release stops mid-pattern");

        // Trigger Mono: release early, still plays to the end, then stops
        auto tm = play (makePattern (pt::PlayMode::TriggerMono, false), { { 0, true, 50, 100 }, { 1000, false, 50, 0 } }, 60);
        check (velAt (tm, 60, 4800 * 3 + 100) == 10 && velAt (tm, 62, 4800 * 4 + 100) == 0,
               "Multi Trigger: runs to the end after release, then stops");

        // Loop: held -> starts over; Hold without loop stops at the end even if held
        auto lp = play (makePattern (pt::PlayMode::Hold, true), { { 0, true, 50, 100 } }, 60);
        check (velAt (lp, 60, 4800 * 5 + 100) == 90, "Multi Loop: still held -> step 1 of the second pass plays");
        auto nl = play (makePattern (pt::PlayMode::Hold, false), { { 0, true, 50, 100 } }, 60);
        check (velAt (nl, 62, 4800 * 4 + 100) == 0, "Multi no loop: stops after one pass even while held");

        // Separate adjacent blocks re-trigger (blink); LED hold suppresses same-colour retriggers
        auto blink = makePattern (pt::PlayMode::Hold, false);
        blink.layers[1].fill (2, 3, blink.layers[1].newId()); // bottom layer: blocks 0-1 and 2-3
        auto b1 = play (blink, { { 0, true, 50, 100 } }, 60);
        int ons62 = 0; for (auto& e : b1) ons62 += e.on && e.note == 62;
        check (ons62 == 2, "Multi: two adjacent blocks -> note re-sent at the second block");
        auto b2 = play (blink, { { 0, true, 50, 100 } }, 60, true);
        int ons62h = 0; for (auto& e : b2) ons62h += e.on && e.note == 62;
        check (ons62h == 1, "Multi + LED hold: unchanged colour is not re-sent");

        // Trigger Poly: overlapping voices
        auto poly = makePattern (pt::PlayMode::TriggerPoly, false);
        auto tp = play (poly, { { 0, true, 50, 100 }, { 4800 * 3 + 100, true, 51, 100 } }, 80);
        check (velAt (tp, 62, 4800 * 4 + 100) == 20 && velAt (tp, 60, 4800 * 4 + 200) == 90,
               "Multi Poly: second voice keeps playing after the first one ends");

        // Range tools
        {
            pt::Layer l;
            l.fill (0, 3, l.newId());            // block 0-3
            pt::insertSteps (l, 2, 2);           // -> 0-1, gap 2-3, 4-5
            check (l.blockAt (0).second == 1 && l.cells[2] == 0 && l.blockAt (4) == std::make_pair (4, 5),
                   "Range: insert steps splits a block and pushes the rest right");
            pt::deleteSteps (l, 2, 3);           // back to 0-1 | 2-3 (same id, adjacent -> one run)
            check (l.blockAt (0) == std::make_pair (0, 3), "Range: delete steps pulls later steps left");
            pt::clearRange (l, 1, 2);
            check (l.blockAt (0) == std::make_pair (0, 0) && l.blockAt (3) == std::make_pair (3, 3), "Range: clear cuts blocks");
            auto cells = pt::copyCells (l, 0, 3);
            pt::pasteCells (l, 4, cells);
            check (l.blockAt (4) == std::make_pair (4, 4) && l.blockAt (7) == std::make_pair (7, 7) && l.cells[4] != l.cells[0],
                   "Range: paste copies blocks with fresh ids");
            pt::fillRange (l, 0, 7);
            check (l.blockAt (0) == std::make_pair (0, 7), "Range: fill makes one block");
        }

        // XML round trip
        pt::Pattern q; q.fromXml (makePattern (pt::PlayMode::TriggerPoly, true).toXml().get());
        check (q == makePattern (pt::PlayMode::TriggerPoly, true), "Multi: pattern XML round trip");
    }
    // 9d) GIF import: decoder + conversion to an animation layer
    {
        // 8x8, 4 frames (PIL-generated): red top-left 4x4 / all green / blue bottom row / frame 0 + white top-right
        static const unsigned char gifData[] = {
        0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x08, 0x00, 0x08, 0x00, 0x81, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xff, 0x0b, 0x4e, 0x45, 0x54, 0x53, 0x43, 0x41, 0x50, 0x45, 0x32, 0x2e, 0x30, 0x03,
        0x01, 0x00, 0x00, 0x00, 0x21, 0xf9, 0x04, 0x04, 0x0a, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x08,
        0x00, 0x00, 0x08, 0x18, 0x00, 0x01, 0x08, 0x04, 0x10, 0xa0, 0x60, 0x80, 0x81, 0x04, 0x0d, 0x22, 0x34, 0x78, 0x70, 0x20,
        0xc3, 0x87, 0x10, 0x23, 0x4a, 0x84, 0x18, 0x10, 0x00, 0x21, 0xf9, 0x04, 0x04, 0x14, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00,
        0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x81, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08,
        0x0f, 0x00, 0x01, 0x08, 0x1c, 0x48, 0xb0, 0xa0, 0xc1, 0x83, 0x08, 0x13, 0x2a, 0x4c, 0x18, 0x10, 0x00, 0x21, 0xf9, 0x04,
        0x04, 0x05, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x81, 0x00, 0x00, 0xff, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x14, 0x00, 0x03, 0x08, 0x1c, 0x48, 0xb0, 0xa0, 0xc1, 0x83, 0x08, 0x13,
        0x2a, 0x0c, 0x00, 0xa0, 0xa1, 0xc3, 0x86, 0x01, 0x01, 0x00, 0x21, 0xf9, 0x04, 0x04, 0x0a, 0x00, 0x00, 0x00, 0x2c, 0x00,
        0x00, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x81, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x08, 0x19, 0x00, 0x03, 0x08, 0x0c, 0x20, 0xa0, 0x20, 0x80, 0x81, 0x04, 0x0b, 0x0a, 0x40, 0xa8, 0x70, 0xe1, 0xc0, 0x86,
        0x10, 0x23, 0x4a, 0x9c, 0x18, 0x31, 0x20, 0x00, 0x3b,
        };
        const auto frames = gif::Decoder::decode (gifData, sizeof (gifData));
        check (frames.size() == 4 && frames[0].delayMs == 100 && frames[1].delayMs == 200 && frames[2].delayMs == 50,
               "GIF: 4 frames with their delays");
        auto px = [&] (int f, int x, int y) { return frames[(size_t) f].image.getPixelAt (x, y); };
        check (frames.size() == 4 && px (0, 0, 0) == juce::Colour (0xffff0000) && px (0, 5, 5) == juce::Colour (0xff000000)
                   && px (1, 3, 3) == juce::Colour (0xff00ff00) && px (2, 2, 7) == juce::Colour (0xff0000ff)
                   && px (2, 2, 2) == juce::Colour (0xff000000) && px (3, 7, 0) == juce::Colour (0xffffffff)
                   && px (3, 1, 1) == juce::Colour (0xffff0000),
               "GIF: frames composited correctly (incl. partial later frames)");

        const auto& lay = ac::launchpadLayout (4); // X / Mini MK3 Custom Mode 3: 8x8 drum numbering
        gifimport::Options opt; opt.stepMs = 50.0;
        auto res = gifimport::convert (frames, lay, opt, "GIF test");
        const int tl = lay.at (0, 0).note, br = lay.at (7, 7).note, tr = lay.at (7, 0).note;
        check (res.length == 9 && res.layer.anim, "GIF: frame delays -> 2+4+1+2 = 9 steps at 50 ms");
        check (res.layer.frames[0][(size_t) tl] == 5 && res.layer.frames[0][(size_t) br] == 0 && res.layer.frames[1][(size_t) tl] == 5
                   && res.layer.frames[2][(size_t) br] == 21 && res.layer.frames[6][(size_t) br] == 45
                   && res.layer.frames[6][(size_t) tl] == 0 && res.layer.frames[7][(size_t) tr] == 3,
               "GIF: pixels -> nearest palette colours on the layout's pads (red 5, green 21, blue 45, white 3, black off)");

        // the animation layer plays: frame changes retrigger, unchanged pads are held
        pt::Pattern pat; pat.length = res.length; pat.layers = { res.layer };
        auto c = pt::Compiled::from (pat);
        pt::PatternPlayer pl; pl.prepare (SR);
        mp::Settings s; s.multi = true;
        std::vector<Ev> out;
        for (int b = 0; b < 30; ++b)
        {
            juce::MidiBuffer in, o;
            if (b == 0) in.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 0);
            pl.process (in, o, BS, s, 1000.0, c.get());
            for (const auto m : o)
            {
                auto msg = m.getMessage();
                if (msg.isNoteOn() || msg.isNoteOff())
                    out.push_back ({ (long long) b * BS + m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
            }
        }
        int tlOns = 0; for (auto& e : out) tlOns += e.on && e.note == tl;
        check (tlOns == 3, "GIF playback: top-left pad turns on 3 times (red, green, red) - held while unchanged");

        auto back = pt::Pattern {}; back.fromXml (pat.toXml().get());
        check (back == pat, "GIF: animation layer XML round trip");
    }
    // 9e) Poly input: several held keys at once
    {
        auto velAt = [] (const std::vector<Ev>& ev, int note, long long t) {
            int v = 0;
            for (auto& e : ev) if (e.note == note && e.t <= t) v = e.on ? e.vel : 0;
            return v;
        };
        auto relChord = [] (bool poly) {
            auto s = base(); s.keyVel = {}; s.keyVel[48] = 100; s.keyVel[52] = 80; // +0, +4
            s.pitchMode = mp::PitchMode::Relative; s.gate = 1.0f; s.ledHold = true; s.polyInput = poly;
            return s;
        };
        // D3 at 0, F3 at 100, D3 released after two steps
        const std::vector<Ev> input { { 0, true, 62, 100 }, { 100, true, 65, 100 }, { 4800 * 2 + 10, false, 62, 0 } };

        mp::PulseEngine e; e.prepare (SR);
        auto poly = run (e, relChord (true), 40, keys (input));
        check (velAt (poly, 62, 200) == 100 && velAt (poly, 66, 200) == 80 && velAt (poly, 65, 200) == 100 && velAt (poly, 69, 200) == 80,
               "Poly input: two held keys -> both shifted chords, the second joins immediately");
        check (velAt (poly, 62, 4800 * 3 + 100) == 0 && velAt (poly, 65, 4800 * 3 + 100) == 100,
               "Poly input: releasing one key drops only its chord");

        mp::PulseEngine e2; e2.prepare (SR);
        auto mono = run (e2, relChord (false), 40, keys (input));
        check (velAt (mono, 65, 200) == 0 && velAt (mono, 65, 4800 + 100) == 100 && velAt (mono, 62, 4800 + 100) == 0,
               "Poly input off: only the last key counts (previous behaviour)");

        // Multi Hold: one pattern voice per held key
        pt::Pattern pat; pat.length = 4; pat.mode = pt::PlayMode::Hold;
        pt::Layer l; l.keyVel[48] = 90; l.fill (0, 3, l.newId()); pat.layers = { l };
        auto c = pt::Compiled::from (pat);
        auto playPat = [&] (bool polyIn) {
            pt::PatternPlayer pl; pl.prepare (SR);
            mp::Settings s; s.multi = true; s.pitchMode = mp::PitchMode::Relative; s.polyInput = polyIn;
            std::vector<Ev> out;
            for (int b = 0; b < 30; ++b)
            {
                juce::MidiBuffer in, o;
                keys (input) ((long long) b * BS, in);
                pl.process (in, o, BS, s, 4800.0, c.get());
                for (const auto m : o)
                {
                    auto msg = m.getMessage();
                    if (msg.isNoteOn() || msg.isNoteOff())
                        out.push_back ({ (long long) b * BS + m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
                }
            }
            return out;
        };
        auto mp1 = playPat (true);
        check (velAt (mp1, 62, 200) == 90 && velAt (mp1, 65, 200) == 90 && velAt (mp1, 62, 4800 * 2 + 100) == 0
                   && velAt (mp1, 65, 4800 * 2 + 100) == 90,
               "Poly input, Multi Hold: each key runs its own voice; releasing one stops only that voice");
        auto mp2 = playPat (false);
        check (velAt (mp2, 62, 200) == 0 && velAt (mp2, 65, 200) == 90, "Poly input off, Multi Hold: one voice follows the last key");
    }
    // 9f) Multi follows the main trigger Mode (Always / Release / Latch) and Absolute / Relative
    {
        auto velAt = [] (const std::vector<Ev>& ev, int note, long long t) {
            int v = 0;
            for (auto& e : ev) if (e.note == note && e.t <= t) v = e.on ? e.vel : 0;
            return v;
        };
        // one layer: key C2 (48) at steps 0-1 of 4 (blinks every pass)
        pt::Pattern pat; pat.length = 4; pat.mode = pt::PlayMode::Hold; pat.loop = false;
        pt::Layer l; l.keyVel[48] = 90; l.fill (0, 1, l.newId()); pat.layers = { l };
        auto c = pt::Compiled::from (pat);
        auto play = [&] (mp::Settings s, std::vector<Ev> input, int blocks) {
            s.multi = true;
            pt::PatternPlayer pl; pl.prepare (SR);
            std::vector<Ev> out;
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer in, o;
                keys (input) ((long long) b * BS, in);
                pl.process (in, o, BS, s, 4800.0, c.get());
                for (const auto m : o)
                {
                    auto msg = m.getMessage();
                    if (msg.isNoteOn() || msg.isNoteOff())
                        out.push_back ({ (long long) b * BS + m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
                }
            }
            return out;
        };
        const long long P = 4800 * 4; // one pattern pass

        mp::Settings always; always.mode = mp::Mode::Always; always.pitchMode = mp::PitchMode::Absolute;
        auto a1 = play (always, {}, 100);
        check (velAt (a1, 48, 100) == 90 && velAt (a1, 48, P * 2 + 100) == 90 && velAt (a1, 48, P * 2 + 4800 * 2 + 100) == 0,
               "Multi Always + Absolute: loops without any input");
        auto a2 = play (always, { { P + 2000, true, 62, 100 } }, 100);
        check (velAt (a2, 48, P * 2 + 100) == 90 && velAt (a2, 62, P * 2 + 100) == 0, "Multi Always + Absolute: input pitch ignored");
        always.pitchMode = mp::PitchMode::Relative;
        auto a3 = play (always, { { P + 2000, true, 62, 100 }, { P + 3000, false, 62, 0 } }, 100);
        check (velAt (a3, 48, 100) == 90 && velAt (a3, 62, P * 2 + 100) == 90 && velAt (a3, 48, P * 2 + 100) == 0,
               "Multi Always + Relative: keeps looping, shifted to the last input (C2 before any input)");

        mp::Settings latchS; latchS.mode = mp::Mode::Release; latchS.latch = true; latchS.fireOnRelease = false;
        auto r1 = play (latchS, { { 0, true, 48, 100 }, { 1000, false, 48, 0 } }, 100);
        check (velAt (r1, 48, P * 2 + 100) == 90, "Multi Release + Latch: keeps looping after the key is released");

        mp::Settings fr; fr.mode = mp::Mode::Release; fr.latch = false; fr.fireOnRelease = true;
        auto r2 = play (fr, { { 0, true, 48, 100 }, { 3000, false, 48, 0 } }, 100);
        check (velAt (r2, 48, 2000) == 0 && velAt (r2, 48, 3100) == 90 && velAt (r2, 48, 3000 + P + 100) == 0,
               "Multi Fire on Release: plays once, starting at release");

        mp::Settings frl = fr; frl.latch = true;
        auto r3 = play (frl, { { 0, true, 48, 100 }, { 3000, false, 48, 0 }, { 3000 + P * 2 + 100, true, 48, 100 } }, 100);
        check (velAt (r3, 48, 3000 + P + 100) == 90 && velAt (r3, 48, 3000 + P * 2 + 500) == 0,
               "Multi Fire on Release + Latch: loops from release until the next press");
    }
    // 9g) Fixes and timing options: double hit, bus order, Multi grid start, short tap
    {
        auto velAt = [] (const std::vector<Ev>& ev, int note, long long t) {
            int v = 0;
            for (auto& e : ev) if (e.note == note && e.t <= t) v = e.on ? e.vel : 0;
            return v;
        };
        auto onsIn = [] (const std::vector<Ev>& ev, int note, long long a, long long b) {
            int n = 0;
            for (auto& e : ev) n += e.on && e.note == note && e.t >= a && e.t <= b;
            return n;
        };

        // (1) poly join just before a free-clock step: one hit, not two
        {
            mp::PulseEngine e; e.prepare (SR);
            auto s = base(); s.keyVel = {}; s.keyVel[48] = 100; s.pitchMode = mp::PitchMode::Relative; s.gate = 1.0f;
            auto out = run (e, s, 30, keys ({ { 0, true, 62, 100 }, { 4700, true, 65, 100 } }));
            check (onsIn (out, 62, 4700, 4800) == 1 && onsIn (out, 65, 4700, 4800) == 1,
                   "Fix: poly join right before a free-clock step -> no double hit");
            check (onsIn (out, 62, 9000, 10000) == 1, "Fix: the regular hits continue after the join");
        }
        // (2) consumer gets two blocks of one contributor at once: block order kept
        {
            auto tb = std::make_unique<ac::TrackBus>();
            ac::TrackConsumer c; tb->setMember (1, 1, true);
            juce::MidiBuffer m1, m2, out;
            c.consume (*tb, 1, 512, out); out.clear();
            m1.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90), 400);
            m2.addEvent (juce::MidiMessage::noteOff (1, 60), 100);
            m2.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 50), 200);
            tb->publish (2, 1, 1, m1); tb->publish (3, 1, 1, m2);
            c.consume (*tb, 4, 512, out);
            std::vector<int> seq; for (const auto ev : out) seq.push_back (ev.getMessage().isNoteOn() ? ev.getMessage().getVelocity() : 0);
            check (c.soundingVel (60) == 50 && seq == std::vector<int> { 90, 0, 50 },
                   "Fix: late blocks on a global track keep their order (on 90, off, on 50)");
        }
        // (3) Multi start sync against Live's grid (1/16 at 120 BPM = 6000 samples per step)
        {
            pt::Pattern pat; pat.length = 4; pat.mode = pt::PlayMode::Hold; pat.loop = true;
            pt::Layer l0, l2; l0.keyVel[60] = 90; l0.fill (0, 0, l0.newId()); l2.keyVel[64] = 70; l2.fill (2, 2, l2.newId());
            pat.layers = { l0, l2 };
            auto c = pt::Compiled::from (pat);
            auto play = [&] (int sync, long long pressAt, double startPpq) {
                pt::PatternPlayer pl; pl.prepare (SR);
                mp::Settings s; s.multi = true; s.sync = true; s.division = 10; s.patSync = sync;
                mp::HostTime t; t.bpm = 120.0; t.playing = true; t.hasPpq = true; t.ppq = startPpq;
                std::vector<Ev> out;
                for (int b = 0; b < 120; ++b)
                {
                    juce::MidiBuffer in, o;
                    keys ({ { pressAt, true, 50, 100 } }) ((long long) b * BS, in);
                    pl.process (in, o, BS, s, 6000.0, c.get(), t);
                    for (const auto m : o)
                    {
                        auto msg = m.getMessage();
                        if (msg.isNoteOn() || msg.isNoteOff())
                            out.push_back ({ (long long) b * BS + m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
                    }
                    t.ppq += BS * 2.0 / SR; // 120 BPM: 2 quarters per second
                }
                return out;
            };
            auto free = play (0, 1000, 0.0);
            check (velAt (free, 60, 1000) == 90, "Multi start on press: plays at the press (1000)");
            auto next = play (1, 1000, 0.0);
            check (velAt (next, 60, 5999) == 0 && velAt (next, 60, 6000) == 90 && velAt (next, 64, 18000) == 70,
                   "Multi start on next step: waits for the grid (6000), then steps on the grid (18000)");
            auto lock = play (2, 13000, 0.0); // song is in step 2 at 13000 (12000..17999)
            check (velAt (lock, 64, 13000) == 70 && velAt (lock, 60, 13000) == 0 && velAt (lock, 60, 24000) == 90,
                   "Multi lock to song: enters at the song's step and stays in phase (step 0 again at 24000)");
        }
        // (4) short tap: released before the first hit
        {
            auto s = base(); s.retrigger = false; s.gate = 0.5f;
            s.sync = true; s.division = 10; // transport stopped: clock runs at 120 BPM, first hit one step (6000) after the press
            mp::PulseEngine e1; e1.prepare (SR);
            auto off = run (e1, s, 30, keys ({ { 0, true, 60, 100 }, { 1000, false, 60, 0 } }));
            check (onsIn (off, 60, 0, 20000) == 0, "Short tap off (default): a tap shorter than a step plays nothing");
            s.shortTap = true;
            mp::PulseEngine e2; e2.prepare (SR);
            auto on = run (e2, s, 30, keys ({ { 0, true, 60, 100 }, { 1000, false, 60, 0 } }));
            check (onsIn (on, 60, 1000, 1000) == 1 && onsIn (on, 60, 1001, 20000) == 0, "Short tap on: exactly one hit, at the release");

            pt::Pattern pat; pat.length = 4; pat.mode = pt::PlayMode::Hold;
            pt::Layer l; l.keyVel[60] = 90; l.fill (0, 3, l.newId()); pat.layers = { l };
            auto c = pt::Compiled::from (pat);
            for (bool st : { false, true })
            {
                pt::PatternPlayer pl; pl.prepare (SR);
                mp::Settings ms; ms.multi = true; ms.sync = true; ms.division = 10; ms.patSync = 1; ms.shortTap = st;
                mp::HostTime t; t.bpm = 120.0; t.playing = true; t.hasPpq = true;
                std::vector<Ev> out;
                for (int b = 0; b < 60; ++b)
                {
                    juce::MidiBuffer in, o;
                    keys ({ { 1000, true, 50, 100 }, { 2000, false, 50, 0 } }) ((long long) b * BS, in);
                    pl.process (in, o, BS, ms, 6000.0, c.get(), t);
                    for (const auto m : o)
                        if (m.getMessage().isNoteOn()) out.push_back ({ (long long) b * BS + m.samplePosition, true, m.getMessage().getNoteNumber(), 90 });
                    t.ppq += BS * 2.0 / SR;
                }
                const int n = (int) out.size();
                check (st ? (n == 1 && out[0].t == 6000) : n == 0,
                       st ? "Short tap on, Multi waiting for the grid: plays its first step at the grid (6000)"
                          : "Short tap off, Multi waiting for the grid: a tap released before the grid plays nothing");
            }
        }
    }
    // 9h) No dropped input, no added latency: every press sounds at its own sample (random storm)
    {
        for (int mode = 0; mode < 3; ++mode) // plain poly Relative / plain poly + LED hold / Multi Trigger Poly
        {
            std::mt19937 rng (77 + mode);
            std::vector<Ev> input;
            std::array<bool, 128> isDown {};
            long long t = 0;
            for (int k = 0; k < 2000; ++k)
            {
                t += std::uniform_int_distribution<int> (1, 900) (rng);
                const int n = std::uniform_int_distribution<int> (40, 80) (rng);
                input.push_back ({ t, ! isDown[(size_t) n], n, 100 });
                isDown[(size_t) n] = ! isDown[(size_t) n];
            }
            const int blocks = (int) (t / BS) + 20;
            std::vector<Ev> out;
            auto s = base(); s.keyVel = {}; s.keyVel[48] = 100; s.pitchMode = mp::PitchMode::Relative; s.gate = 0.5f;
            s.ledHold = mode == 1;
            if (mode < 2)
            {
                mp::PulseEngine e; e.prepare (SR);
                out = run (e, s, blocks, keys (input));
            }
            else
            {
                pt::Pattern pat; pat.length = 4; pat.mode = pt::PlayMode::TriggerPoly;
                pt::Layer l; l.keyVel[48] = 100; l.fill (0, 1, l.newId()); pat.layers = { l };
                auto c = pt::Compiled::from (pat);
                pt::PatternPlayer pl; pl.prepare (SR);
                s.multi = true;
                for (int b = 0; b < blocks; ++b)
                {
                    juce::MidiBuffer in, o;
                    keys (input) ((long long) b * BS, in);
                    pl.process (in, o, BS, s, 4800.0, c.get());
                    for (const auto m : o)
                        if (m.getMessage().isNoteOn())
                            out.push_back ({ (long long) b * BS + m.samplePosition, true, m.getMessage().getNoteNumber(), 0 });
                }
            }
            int presses = 0, answered = 0;
            for (auto& in : input)
            {
                if (! in.on) continue;
                ++presses;
                bool hit = false, lit = false;
                for (auto& o : out)
                {
                    if (o.note != in.note || o.t > in.t) continue;
                    if (o.on && o.t == in.t) hit = true;
                    lit = o.on; // state at the press (LED hold keeps an unchanged, still-lit note instead of re-sending it)
                }
                answered += (hit || (mode == 1 && lit)) ? 1 : 0;
            }
            const char* names[] = { "plain Relative poly", "plain Relative poly + LED hold", "Multi Trigger Poly" };
            check (presses > 900 && answered == presses,
                   (juce::String ("No dropped input / no latency (") + names[mode] + "): every press sounds at its own sample").toRawUTF8());
        }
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
    // 11) Launchpad layouts (note at col, row-from-top)
    {
        auto n = [] (int id, int col, int rt) { return ac::launchpadLayout (id).at (col, rt).note; };
        check (n (0, 0, 7) == 11 && n (0, 7, 0) == 88 && n (0, 8, 4) == 49 && n (2, 0, 7) == 11,
               "MK2 Session / User 2: 11 bottom-left, 88 top-right, scene x9");
        check (n (1, 0, 7) == 36 && n (1, 0, 6) == 40 && n (1, 3, 0) == 67 && n (1, 4, 7) == 68 && n (1, 7, 0) == 99,
               "MK2 User 1: 36 bottom-left, 40 above it, halves 36-67 / 68-99");
        check (n (1, 8, 0) == 100 && n (1, 8, 7) == 107, "MK2 User 1: side buttons 100 top .. 107 bottom");
        check (n (3, 0, 0) == 91 && n (3, 8, 0) == 99 && n (3, 0, 8) == 11 && n (3, 8, 1) == 89,
               "X / Mini MK3 Programmer: top row 91-98, logo 99, grid 11-88, side 19-89");
        check (n (5, 0, 0) == 90 && n (5, 0, 8) == 10 && n (5, 9, 1) == 89 && n (5, 1, 9) == 101 && n (5, 8, 10) == 8,
               "Pro MK3 Programmer: shift 90, left 10-80, right 19-89, bottom rows 101-108 and 1-8");
        check (n (6, 0, 0) == -1 && n (6, 1, 0) == 91 && n (6, 1, 9) == 1 && n (6, 0, 1) == 80,
               "Pro (2015) Programmer: 10x10 with empty corners");
        check (n (7, 0, 0) == 0 && n (7, 7, 7) == 119 && n (7, 8, 7) == 120 && ac::launchpadLayout (7).palette == ac::PaletteKind::RedGreen,
               "S / Mini X-Y: 16 x row-from-top + col, scene x8, red/green colours");
        check (ac::nearestVelocity (ac::PaletteKind::RedGreen, juce::Colours::red) == 15
                   && ac::nearestVelocity (ac::PaletteKind::RedGreen, juce::Colour (0xff00ff00)) == 60
                   && ac::nearestVelocity (ac::PaletteKind::RedGreen, juce::Colour (0xffffff00)) == 63,
               "Red/green palette: red 15, green 60, amber 63 (Novation's examples)");
    }
    // 11b) Custom layouts
    {
        auto l = ac::launchpadLayout (0); // MK2 Session 9x8
        ac::resizeLayout (l, 10, 9);
        check (l.numCols() == 10 && l.numRows() == 9 && l.at (0, 0).note == 81 && l.at (9, 0).note == -1,
               "Custom layout: resize keeps cells anchored top-left");
        ac::autoNumber (l, 36, 1, 8);
        check (l.at (0, 8).note == 36 && l.at (1, 8).note == 37 && l.at (0, 7).note == 44, "Custom layout: auto-number from the bottom-left");
        l.rows[0][9] = { 5, true };
        l.palette = ac::PaletteKind::RedGreen;
        auto back = ac::layoutFromXml (*ac::layoutToXml (l));
        bool same = back.numCols() == l.numCols() && back.numRows() == l.numRows() && back.palette == l.palette;
        for (int rt = 0; rt < l.numRows(); ++rt)
            for (int c = 0; c < l.numCols(); ++c)
                same = same && back.at (c, rt).note == l.at (c, rt).note && back.at (c, rt).round == l.at (c, rt).round;
        check (same, "Custom layout: XML round trip (notes, round flags, palette)");
    }
    // 12) Global track: layered merge, one block late
    {
        auto tb = std::make_unique<ac::TrackBus>();
        ac::TrackConsumer c;
        const int hi = 1, lo = 2;
        tb->setMember (hi, 2, true);
        tb->setMember (lo, 1, true);

        auto pub = [&] (juce::uint64 round, int id, int layer, std::vector<std::tuple<int, bool, int, int>> evs) {
            juce::MidiBuffer m;
            for (auto& [pos, on, note, vel] : evs)
                m.addEvent (on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) vel) : juce::MidiMessage::noteOff (1, note), pos);
            tb->publish (round, id, layer, m);
        };
        auto take = [&] (juce::uint64 round) {
            juce::MidiBuffer out;
            c.consume (*tb, round, 512, out);
            std::vector<Ev> v;
            for (const auto m : out)
            {
                auto msg = m.getMessage();
                v.push_back ({ m.samplePosition, msg.isNoteOn(), msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0 });
            }
            return v;
        };

        take (1); // prime: history before the consumer started is skipped
        pub (1, lo, 1, { { 0, true, 60, 10 }, { 0, true, 62, 20 } });
        pub (1, hi, 2, { { 0, true, 60, 90 } });
        check (take (1).empty(), "Bus: same-round output is held back (1 block latency)");
        auto r2 = take (2);
        int on60 = 0, on62 = 0, vel60 = 0;
        for (auto& e : r2) { if (e.on && e.note == 60) { ++on60; vel60 = e.vel; } if (e.on && e.note == 62) ++on62; }
        check (on60 == 1 && vel60 == 90 && on62 == 1, "Bus: overlapping pitch -> higher layer wins, others pass");

        pub (2, lo, 1, { { 3, false, 60, 0 }, { 3, true, 60, 11 } }); // lower layer retriggers under the top
        check (take (3).empty(), "Bus: lower-layer retrigger is masked while the top holds");

        pub (3, hi, 2, { { 5, false, 60, 0 } });
        auto r4 = take (4);
        check (r4.size() == 2 && ! r4[0].on && r4[1].on && r4[1].vel == 11 && r4[1].t == 5,
               "Bus: when the top releases, the lower layer shows through");

        pub (4, hi, 2, { { 7, true, 60, 99 } });
        pub (4, hi, 2, {});
        auto r5 = take (5);
        check (c.soundingVel (60) == 99 && r5.size() == 2, "Bus: top layer comes back over the lower one");

        tb->setMember (lo, 0, false);
        auto r6 = take (6);
        int offs62 = 0; for (auto& e : r6) offs62 += (! e.on && e.note == 62);
        check (offs62 == 1 && c.soundingVel (60) == 99, "Bus: unregistered plugin's notes are released");

        tb->setMember (3, 2, true); // same layer as hi: most recent note-on wins
        pub (6, 3, 2, { { 1, true, 60, 33 } });
        take (7);
        check (c.soundingVel (60) == 33, "Bus: equal layers -> most recent note wins");
    }
    // 12b) Reordering layers across instances
    {
        auto& bus = ac::GlobalBus::get();
        const int a = bus.newId(), b = bus.newId(), c = bus.newId();
        std::map<int, int> applied;
        for (int id : { a, b, c }) bus.registerInstance (id, [&applied, id] (int layer) { applied[id] = layer; });
        bus.track (100).setMember (a, 1, true);
        bus.track (100).setMember (b, 1, true);
        bus.track (100).setMember (c, 5, true);
        bus.reorder (100, { b, c, a });
        auto m = bus.membersOf (100);
        check (applied[b] == 3 && applied[c] == 2 && applied[a] == 1, "Layers: reorder sets each plugin's Layer (top = N)");
        check (m.size() == 3 && m[0].id == b && m[1].id == c && m[2].id == a, "Layers: membersOf lists top layer first");
        for (int id : { a, b, c }) { bus.unregisterInstance (id); bus.track (100).setMember (id, 0, false); }
    }
    // 12c) Launchpad palette mapping
    {
        check (ac::nearestPaletteIndex (juce::Colours::red) == 5 && ac::nearestPaletteIndex (juce::Colours::white) == 3,
               "Palette: pure red -> #5, white -> #3");
        int roundTrip = 0;
        for (int i = 1; i < 128; ++i)
            roundTrip += ac::paletteColour (ac::nearestPaletteIndex (ac::paletteColour (i))) == ac::paletteColour (i);
        check (roundTrip == 127, "Palette: every palette colour maps back to an identical colour");
        check (ac::nearestPaletteIndex (juce::Colours::black) != 0, "Palette: never picks 0 (off)");
    }
    // 13) Macro presets
    {
        ac::MacroPresets p;
        mp::Settings s; s.keyVel[40] = 77; s.mode = mp::Mode::Always; s.gate = 0.9f; s.multi = true;
        pt::Pattern pat; pat.length = 8; pt::Layer l; l.keyVel[11] = 5; l.fill (2, 5, l.newId()); pat.layers = { l };
        const auto k = ac::macroKey (12, 0, 127, 5);
        p.set (k, s, pat);
        check (p.lookup (k) != nullptr && p.lookup (k)->settings.keyVel[40] == 77 && p.lookup (ac::macroKey (12, 0, 127, 6)) == nullptr,
               "Presets: exact macro combination lookup");
        check (p.lookup (k)->pattern != nullptr && p.lookup (k)->pattern->layers[0].start[2] == 1 && p.lookup (k)->pattern->length == 8,
               "Presets: Multi pattern stored with the preset (audio side)");
        auto xml = p.toXml();
        ac::MacroPresets q; q.fromXml (xml.get());
        check (q.get (k) != nullptr && q.get (k)->settings == s && q.get (k)->pattern == pat, "Presets: XML round trip incl. pattern");
        check (ac::macroKeyText (k) == "12/0/127/5", "Presets: key text");
    }

    std::printf ("\n%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
