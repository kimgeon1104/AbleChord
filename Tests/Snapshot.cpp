// Renders the plugin editor to a PNG so the layout can be checked without a DAW.
// Usage: AbleChordShot out.png [rel] [lp] [drum]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <windows.h>
#include <dbghelp.h>
#include <cstdlib>
#include <new>
#include <random>

// Allocation counter for the real-time check: counts operator new while gCountAllocs is set.
static thread_local bool gCountAllocs = false; // per thread: only the thread inside processBlock counts
static std::atomic<int> gAllocs { 0 };
static size_t gAllocSizes[32] {};
static void* gAllocStack[4][12] {};
static int gAllocFrames[4] {};
void* operator new (std::size_t n)
{
    if (gCountAllocs) { const int k = gAllocs++; if (k < 32) gAllocSizes[k] = n; if (k < 4) gAllocFrames[k] = (int) CaptureStackBackTrace (1, 12, gAllocStack[k], nullptr); }
    if (void* p = std::malloc (n != 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 2; i < argc; ++i) args.add (argv[i]);

    if (args.contains ("drag"))
    {
        // Layer list: hold the bottom card, drag it to the top, and check the order and layers.
        LayerList list;
        list.setSize (180, 300);
        list.setEntries ({ { 1, "A", 3, false }, { 2, "B", 2, true }, { 3, "C", 1, false } });
        std::vector<int> got;
        list.onReorder = [&] (const std::vector<int>& ids) { got = ids; };

        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto t0 = juce::Time::getCurrentTime();
        auto ev = [&] (float y, bool dragged) {
            return juce::MouseEvent (src, { 50.0f, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &list, &list, t0, { 50.0f, 2 * 52.0f + 20.0f }, t0, 1, dragged);
        };
        // quick drag without holding must not reorder
        list.mouseDown (ev (2 * 52.0f + 20.0f, false));
        list.mouseDrag (ev (10.0f, true));
        list.mouseUp (ev (10.0f, true));
        const bool quickIgnored = got.empty();

        list.mouseDown (ev (2 * 52.0f + 20.0f, false));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400); // hold
        list.mouseDrag (ev (60.0f, true));
        list.mouseDrag (ev (10.0f, true));
        list.mouseUp (ev (10.0f, true));
        const auto& e = list.getEntries();
        const bool ok = quickIgnored && got == std::vector<int> { 3, 1, 2 } && e[0].id == 3 && e[0].layer == 3 && e[2].layer == 1;
        std::printf ("[%s] layer drag: quick drag ignored=%d, order after hold+drag = %d %d %d\n", ok ? "PASS" : "FAIL",
                     (int) quickIgnored, got.size() > 0 ? got[0] : -1, got.size() > 1 ? got[1] : -1, got.size() > 2 ? got[2] : -1);
        return ok ? 0 : 1;
    }

    // gifdump <in.gif> <outDir>: write every decoded frame as PNG (decoder check against PIL)
    if (args.size() >= 3 && args[0] == "gifdump")
    {
        juce::MemoryBlock data;
        juce::File (args[1]).loadFileAsData (data);
        const auto frames = gif::Decoder::decode (data.getData(), data.getSize());
        juce::File dir (args[2]);
        dir.createDirectory();
        for (size_t i = 0; i < frames.size(); ++i)
        {
            auto f = dir.getChildFile ("f" + juce::String ((int) i).paddedLeft ('0', 3) + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (frames[i].image, os);
        }
        std::printf ("decoded %d frames\n", (int) frames.size());
        return frames.empty() ? 1 : 0;
    }

    // macroswitch: a key press arriving one block before the macro selects a Multi preset must
    // start the pattern without a second press (plain -> Multi, and Multi Always -> Multi Trigger).
    if (args.contains ("macroswitch"))
    {
        auto runCase = [] (bool fromMulti, bool tap) {
            AbleChordProcessor m;
            m.prepareToPlay (48000.0, 512);
            auto set = [&] (const char* id, float v) { auto* prm = m.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            set ("sync", 0); set ("rateHz", 20);
            // preset at macro 1/0/0/0: Multi, Hold mode, Trigger Mono pattern with one block on key 70
            pt::Pattern pat; pat.length = 8; pat.mode = pt::PlayMode::TriggerMono;
            pt::Layer l; l.keyVel[70] = 77; l.fill (0, 7, l.newId()); pat.layers = { l };
            set ("multi", 1); set ("mode", 0);
            m.setPattern (pat);
            set ("macro1", 1);
            m.storePreset();
            // starting point at macro 0: plain engine, or Multi in Always mode with an empty-ish pattern
            set ("macro1", 0);
            pt::Pattern other; other.length = 4; pt::Layer o; o.keyVel[10] = 5; other.layers = { o };
            m.setPattern (other);
            set ("multi", fromMulti ? 1.0f : 0.0f);
            set ("mode", fromMulti ? 2.0f : 0.0f);
            juce::AudioBuffer<float> audio (2, 512);
            int on70 = 0;
            for (int blk = 0; blk < 20; ++blk)
            {
                juce::MidiBuffer buf;
                buf.ensureSize (2048);
                if (blk == 2) buf.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 100);
                if (blk == 2 && tap) buf.addEvent (juce::MidiMessage::noteOff (1, 50), 300);
                if (blk == 3) set ("macro1", 1); // the macro lands one block later
                m.processBlock (audio, buf);
                for (const auto e : buf) on70 += e.getMessage().isNoteOn() && e.getMessage().getNoteNumber() == 70;
            }
            return on70;
        };
        const int a = runCase (false, false), b = runCase (true, false), c = runCase (false, true);
        const bool ok = a > 0 && b > 0 && c > 0;
        std::printf ("[%s] macro switch: pattern starts without a second press (plain->Multi held %d, Always->Trigger %d, plain->Multi tap %d)\n",
                     ok ? "PASS" : "FAIL", a, b, c);
        return ok ? 0 : 1;
    }

    // bench: average processBlock time for a few heavy setups (512 samples @ 48 kHz = 10.67 ms budget)
    if (args.contains ("bench"))
    {
        auto bench = [] (const char* label, std::function<void (AbleChordProcessor&)> setup, int heldKeys) {
            AbleChordProcessor m;
            m.prepareToPlay (48000.0, 512);
            setup (m);
            juce::AudioBuffer<float> audio (2, 512);
            const int blocks = 4000;
            double total = 0, worst = 0;
            int events = 0;
            for (int blk = 0; blk < blocks; ++blk)
            {
                juce::MidiBuffer buf;
                buf.ensureSize (8192);
                if (blk == 1)
                    for (int k = 0; k < heldKeys; ++k) buf.addEvent (juce::MidiMessage::noteOn (1, 40 + k, (juce::uint8) 100), k);
                const auto t0 = juce::Time::getHighResolutionTicks();
                m.processBlock (audio, buf);
                const double us = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6;
                events += buf.getNumEvents();
                if (blk > 10) { total += us; worst = juce::jmax (worst, us); }
            }
            const double avg = total / (blocks - 11);
            std::printf ("%-46s avg %7.2f us  worst %8.2f us  (%.3f%% of the block)  %d MIDI events\n", label, avg, worst,
                         avg / 10666.7 * 100.0, events);
        };
        auto set = [] (AbleChordProcessor& m, const char* id, float v) { auto* prm = m.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };

        bench ("Plain Always, 1/64 free 100 Hz, 24 keys", [&] (AbleChordProcessor& m) {
            set (m, "mode", 2); set (m, "sync", 0); set (m, "rateHz", 100);
            m.clearKeys(); for (int k = 0; k < 24; ++k) m.setKeyVel (36 + k * 3, 90);
        }, 0);
        bench ("Plain Relative, poly 8 keys held, 24 keys", [&] (AbleChordProcessor& m) {
            set (m, "pitchMode", 1); set (m, "sync", 0); set (m, "rateHz", 100);
            m.clearKeys(); for (int k = 0; k < 24; ++k) m.setKeyVel (36 + k, 90);
        }, 8);
        bench ("Multi 16 layers x 16 keys, Poly 16 voices", [&] (AbleChordProcessor& m) {
            set (m, "sync", 0); set (m, "rateHz", 100); set (m, "multi", 1);
            pt::Pattern p; p.length = 64; p.mode = pt::PlayMode::TriggerPoly; p.loop = true;
            for (int li = 0; li < 16; ++li)
            {
                pt::Layer l; for (int k = 0; k < 16; ++k) l.keyVel[(size_t) (11 + li * 5 + k) % 128] = (juce::uint8) (5 + li);
                for (int st = li % 2; st < 64; st += 2) l.fill (st, st, l.newId());
                p.layers.push_back (l);
            }
            m.setPattern (p);
        }, 16);
        bench ("Multi GIF-style animation, 128 pads every step", [&] (AbleChordProcessor& m) {
            set (m, "sync", 0); set (m, "rateHz", 100); set (m, "multi", 1); set (m, "mode", 2);
            pt::Pattern p; p.length = 256; pt::Layer l; l.makeAnim();
            for (int st = 0; st < 256; ++st) for (int n = 0; n < 128; ++n) l.frames[(size_t) st][(size_t) n] = (juce::uint8) (1 + (st + n) % 127);
            p.layers = { l };
            m.setPattern (p);
        }, 0);
        return 0;
    }

    // fuzz: random input storms + random settings through real processors; checks the output for
    // duplicate note-ons, note-offs without a note-on, time order, stuck notes after release,
    // audio-thread allocations and processing time. "fuzz" = local engine, "fuzzbus" = global tracks.
    if (args.contains ("fuzz") || args.contains ("fuzzbus"))
    {
        struct Checker
        {
            std::array<std::array<bool, 128>, 17> on {};
            long long dupOn = 0, strayOff = 0, badOrder = 0, events = 0, maxPerBlock = 0;
            juce::String busiest;
            void feed (const juce::MidiBuffer& b, int numSamples)
            {
                int last = -1, n = 0;
                for (const auto e : b)
                {
                    const auto m = e.getMessage();
                    if (e.samplePosition < last || e.samplePosition < 0 || e.samplePosition >= numSamples) ++badOrder;
                    last = e.samplePosition;
                    if (! (m.isNoteOn() || m.isNoteOff())) continue;
                    ++n;
                    auto& s = on[(size_t) m.getChannel()][(size_t) m.getNoteNumber()];
                    if (m.isNoteOn()) { if (s) ++dupOn; s = true; }
                    else { if (! s) ++strayOff; s = false; }
                }
                events += n;
                if (n > maxPerBlock)
                {
                    busiest.clear();
                    int shown = 0;
                    for (const auto e : b)
                        if (shown++ < 24)
                            busiest << (e.getMessage().isNoteOn() ? "+" : "-") << e.getMessage().getNoteNumber() << "@" << e.samplePosition << " ";
                }
                maxPerBlock = juce::jmax (maxPerBlock, (long long) n);
            }
            int sounding() const { int n = 0; for (auto& c : on) for (bool b : c) n += b; return n; }
        };

        std::mt19937 rng (12345);
        auto rnd = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
        auto set = [] (AbleChordProcessor& m, const char* id, float v) { auto* prm = m.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        auto randomPattern = [&] () {
            pt::Pattern p; p.length = rnd (2, 32); p.mode = (pt::PlayMode) rnd (0, 2); p.loop = rnd (0, 1) == 1;
            const int layers = rnd (1, 4);
            for (int li = 0; li < layers; ++li)
            {
                pt::Layer l; l.name = "L" + juce::String (li);
                if (rnd (0, 4) == 0)
                {
                    l.makeAnim();
                    for (int st = 0; st < p.length; ++st) for (int k = 0; k < 6; ++k) if (rnd (0, 2) == 0) l.frames[(size_t) st][(size_t) rnd (30, 90)] = (juce::uint8) rnd (1, 127);
                }
                else
                {
                    for (int k = rnd (1, 6); k > 0; --k) l.keyVel[(size_t) rnd (30, 90)] = (juce::uint8) rnd (1, 127);
                    for (int b = rnd (1, 5); b > 0; --b) { const int a = rnd (0, p.length - 1); l.fill (a, juce::jmin (p.length - 1, a + rnd (0, 4)), l.newId()); }
                }
                p.layers.push_back (l);
            }
            return p;
        };
        auto randomise = [&] (AbleChordProcessor& m) {
            set (m, "mode", (float) rnd (0, 2)); set (m, "fireOnRelease", (float) rnd (0, 1)); set (m, "latch", (float) rnd (0, 1));
            set (m, "pitchMode", (float) rnd (0, 1)); set (m, "polyInput", (float) rnd (0, 1)); set (m, "ledHold", (float) rnd (0, 1));
            set (m, "gate", (float) rnd (5, 100)); set (m, "sync", (float) rnd (0, 1)); set (m, "division", (float) rnd (7, 14));
            set (m, "rateHz", (float) rnd (4, 50)); set (m, "retrigger", (float) rnd (0, 1)); set (m, "shortTap", (float) rnd (0, 1));
            set (m, "patSync", (float) rnd (0, 2)); set (m, "channel", (float) rnd (1, 16)); set (m, "velWeight", (float) rnd (0, 100));
            set (m, "multi", (float) rnd (0, 1));
            m.clearKeys();
            for (int k = rnd (1, 10); k > 0; --k) m.setKeyVel (rnd (30, 90), rnd (1, 127));
            m.setPattern (randomPattern());
        };
        auto spin = [] (double ms) { const auto t0 = juce::Time::getHighResolutionTicks(); while (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1000.0 < ms) {} };

        const bool busMode = args.contains ("fuzzbus");
        const int bs = busMode ? 64 : 256;
        const double sr = 48000.0;
        long long dup = 0, stray = 0, order = 0, stuck = 0, events = 0, maxBlockEvents = 0, allocs = 0;
        double worstUs = 0, sumUs = 0; long long nUs = 0, over200 = 0;
        const int scenarios = busMode ? 4 : 40;

        for (int sc = 0; sc < scenarios; ++sc)
        {
            const int nProc = busMode ? 4 : 1; // bus: 3 contributors + 1 consumer
            std::vector<std::unique_ptr<AbleChordProcessor>> procs;
            for (int i = 0; i < nProc; ++i)
            {
                procs.push_back (std::make_unique<AbleChordProcessor>());
                procs.back()->prepareToPlay (sr, bs);
                randomise (*procs.back());
            }
            if (busMode)
            {
                for (int i = 0; i < 3; ++i) { set (*procs[(size_t) i], "regTrack", 5); set (*procs[(size_t) i], "layer", (float) rnd (1, 3)); set (*procs[(size_t) i], "outMode", (float) rnd (0, 2)); }
                set (*procs[3], "outMode", 1); set (*procs[3], "outTrack", 5); set (*procs[3], "regTrack", 0);
            }
            std::vector<Checker> chk ((size_t) nProc);
            std::vector<juce::MidiBuffer> host ((size_t) nProc);
            for (auto& h : host) h.ensureSize (args.contains ("bighost") ? 1 << 20 : 2048);
            std::vector<std::array<bool, 128>> held ((size_t) nProc);
            juce::AudioBuffer<float> audio (2, bs);
            double ppq = 0, bpm = rnd (60, 200);
            bool playing = rnd (0, 1) == 1;
            struct PH : juce::AudioPlayHead
            {
                double* ppq; double* bpm; bool* playing;
                juce::Optional<PositionInfo> getPosition() const override
                {
                    PositionInfo p; p.setBpm (*bpm); p.setIsPlaying (*playing); p.setPpqPosition (*ppq); return p;
                }
            } ph;
            ph.ppq = &ppq; ph.bpm = &bpm; ph.playing = &playing;
            for (auto& pr : procs) pr->setPlayHead (&ph);

            const int blocks = busMode ? 1500 : 3000, quiet = busMode ? 12000 : 4000; // quiet: release + silence
            for (int blk = 0; blk < blocks + quiet; ++blk)
            {
                const bool storm = blk < blocks;
                if (storm && rnd (0, 400) == 0) for (auto& pr : procs) randomise (*pr);          // settings change mid-stream
                if (storm && rnd (0, 300) == 0) playing = ! playing;                             // transport start / stop
                if (storm && rnd (0, 500) == 0) ppq = rnd (0, 64) * 0.25;                        // loop / jump
                if (storm && rnd (0, 200) == 0) bpm = rnd (60, 200);
                if (blk == blocks) // wind down: Hold mode, no latch, release everything
                    for (auto& pr : procs) { set (*pr, "mode", 0); set (*pr, "latch", 0); set (*pr, "fireOnRelease", 0);
                                             auto* pm = pr->apvts.getParameter ("multi"); juce::ignoreUnused (pm); }

                std::vector<int> order_ (procs.size());
                for (int i = 0; i < (int) procs.size(); ++i) order_[(size_t) i] = i;
                std::shuffle (order_.begin(), order_.end(), rng);
                for (int i : order_)
                {
                    if (busMode && i == 3 && storm && rnd (0, 20) == 0) continue; // the consumer sometimes misses a block
                    auto& buf = host[(size_t) i];
                    buf.clear();
                    if (! busMode || i < 3)
                    {
                        if (storm)
                        {
                            std::array<int, 3> poss {};
                            const int cnt = rnd (0, 3);
                            for (int k = 0; k < cnt; ++k) poss[(size_t) k] = rnd (0, bs - 1);
                            std::sort (poss.begin(), poss.begin() + cnt);
                            for (int k = 0; k < cnt; ++k)
                            {
                                const int n = rnd (40, 70), pos = poss[(size_t) k];
                                if (! held[(size_t) i][(size_t) n]) { buf.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) rnd (1, 127)), pos); held[(size_t) i][(size_t) n] = true; }
                                else { buf.addEvent (juce::MidiMessage::noteOff (1, n), pos); held[(size_t) i][(size_t) n] = false; }
                            }
                        }
                        else if (blk == blocks)
                            for (int n = 0; n < 128; ++n)
                                if (held[(size_t) i][(size_t) n]) { buf.addEvent (juce::MidiMessage::noteOff (1, n), 0); held[(size_t) i][(size_t) n] = false; }
                    }
                    gCountAllocs = blk > 50;
                    const auto t0 = juce::Time::getHighResolutionTicks();
                    procs[(size_t) i]->processBlock (audio, buf);
                    {
                        const double us = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6;
                        worstUs = juce::jmax (worstUs, us); sumUs += us; ++nUs; if (us > 200.0) ++over200;
                    }
                    gCountAllocs = false;
                    if (! busMode || i == 3) chk[(size_t) i].feed (buf, bs);
                }
                if (playing) ppq += bs * bpm / 60.0 / sr;
                if (busMode) spin (bs / sr * 1000.0 * 1.05); // let the round clock see separate callbacks
            }
            if (args.contains ("debug"))
                for (int i = 0; i < nProc; ++i)
                    if (! busMode || i == 3)
                    {
                        auto& pr = *procs[(size_t) i];
                        auto v = [&] (const char* id) { return pr.apvts.getParameter (id)->getCurrentValueAsText(); };
                        juce::String stuckList;
                        for (int ch = 1; ch <= 16; ++ch) for (int n = 0; n < 128; ++n) if (chk[(size_t) i].on[(size_t) ch][(size_t) n]) stuckList << ch << ":" << n << " ";
                        std::printf ("  sc %d: maxEv %lld stuck %d allocs %d | multi %s mode %s pm %s poly %s led %s gate %s sync %s div %s rate %s ret %s tap %s psync %s ch %s pat len %d mode %d loop %d | %s\n",
                                     sc, chk[(size_t) i].maxPerBlock, chk[(size_t) i].sounding(), gAllocs.load(), v ("multi").toRawUTF8(), v ("mode").toRawUTF8(),
                                     v ("pitchMode").toRawUTF8(), v ("polyInput").toRawUTF8(), v ("ledHold").toRawUTF8(), v ("gate").toRawUTF8(), v ("sync").toRawUTF8(),
                                     v ("division").toRawUTF8(), v ("rateHz").toRawUTF8(), v ("retrigger").toRawUTF8(), v ("shortTap").toRawUTF8(), v ("patSync").toRawUTF8(),
                                     v ("channel").toRawUTF8(), pr.getPattern().length, (int) pr.getPattern().mode, (int) pr.getPattern().loop, stuckList.toRawUTF8());
                        if (chk[(size_t) i].maxPerBlock > 300) std::printf ("    busiest block: %s\n", chk[(size_t) i].busiest.toRawUTF8());
                    }
            for (int i = 0; i < nProc; ++i)
                if (! busMode || i == 3)
                {
                    dup += chk[(size_t) i].dupOn; stray += chk[(size_t) i].strayOff; order += chk[(size_t) i].badOrder;
                    stuck += chk[(size_t) i].sounding(); events += chk[(size_t) i].events;
                    maxBlockEvents = juce::jmax (maxBlockEvents, chk[(size_t) i].maxPerBlock);
                }
        }
        if (args.contains ("debug")) { std::printf ("alloc sizes:"); for (int k = 0; k < juce::jmin (32, gAllocs.load()); ++k) std::printf (" %d", (int) gAllocSizes[k]); std::printf ("%c", 10); }
        if (args.contains ("debug"))
        {
            SymInitialize (GetCurrentProcess(), nullptr, TRUE);
            for (int k = 0; k < juce::jmin (4, gAllocs.load()); ++k)
            {
                std::printf ("alloc %d:", k);
                for (int f = 0; f < gAllocFrames[k]; ++f)
                {
                    char buf[sizeof (SYMBOL_INFO) + 256] {};
                    auto* si = reinterpret_cast<SYMBOL_INFO*> (buf);
                    si->SizeOfStruct = sizeof (SYMBOL_INFO); si->MaxNameLen = 255;
                    DWORD64 disp = 0;
                    if (SymFromAddr (GetCurrentProcess(), (DWORD64) gAllocStack[k][f], &disp, si)) std::printf (" < %s", si->Name);
                }
                std::printf ("%c", 10);
            }
        }
        allocs = gAllocs.exchange (0);
        const bool ok = dup == 0 && stray == 0 && order == 0 && stuck == 0 && allocs == 0;
        std::printf ("[%s] %s: %d scenarios, %lld output events | duplicate note-on %lld, note-off without note-on %lld, "
                     "time-order errors %lld, stuck notes after release %lld, allocations %lld | max %lld events/block, worst block %.0f us, average %.1f us, blocks over 200 us %lld of %lld\n",
                     ok ? "PASS" : "FAIL", busMode ? "fuzz global tracks" : "fuzz local engine", scenarios, events, dup, stray, order,
                     stuck, allocs, maxBlockEvents, worstUs, sumUs / juce::jmax (1LL, nUs), over200, nUs);
        return ok ? 0 : 1;
    }

    if (args.contains ("multirt"))
    {
        // Real processor in Multi mode: pattern notes come out, no allocation after warm-up.
        AbleChordProcessor m;
        m.prepareToPlay (48000.0, 512);
        auto set = [&] (const char* id, float v) { auto* prm = m.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        set ("sync", 0); set ("rateHz", 20); set ("multi", 1);
        pt::Pattern pat; pat.length = 8; pat.mode = pt::PlayMode::Hold; pat.loop = true;
        pt::Layer a, b;
        a.keyVel[60] = 90; a.fill (0, 0, a.newId()); a.fill (2, 2, a.newId()); a.fill (4, 6, a.newId());
        b.keyVel[60] = 10; b.keyVel[64] = 30; b.fill (0, 7, b.newId());
        pat.layers = { a, b };
        m.setPattern (pat);
        juce::AudioBuffer<float> audio (2, 512);
        int ons = 0;
        for (int blk = 0; blk < 60; ++blk)
        {
            juce::MidiBuffer buf;
            buf.ensureSize (2048);
            if (blk == 0) buf.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 0);
            gCountAllocs = blk >= 10;
            m.processBlock (audio, buf);
            gCountAllocs = false;
            for (const auto e : buf) ons += e.getMessage().isNoteOn();
        }
        const bool ok = ons >= 10 && gAllocs.load() == 0;
        std::printf ("[%s] multi realtime: %d note-ons over 60 blocks, allocations after warm-up=%d\n", ok ? "PASS" : "FAIL", ons, gAllocs.load());
        return ok ? 0 : 1;
    }

    if (args.contains ("bus"))
    {
        // Integration check: A (layer 1) and B (layer 2) register to track 1, C outputs track 1.
        auto set = [] (AbleChordProcessor& p, const char* id, float v) {
            auto* prm = p.apvts.getParameter (id);
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        };
        AbleChordProcessor a, b, c;
        for (auto* p : { &a, &b, &c }) { p->prepareToPlay (48000.0, 512); set (*p, "mode", 2); set (*p, "sync", 0); set (*p, "rateHz", 10); }
        a.clearKeys(); a.setKeyVel (60, 50); a.setKeyVel (62, 20);
        b.clearKeys(); b.setKeyVel (60, 100); b.setKeyVel (64, 70);
        set (a, "regTrack", 1); set (a, "layer", 1);
        set (b, "regTrack", 1); set (b, "layer", 2);
        set (a, "outMode", 2); // Off: A only feeds the track
        set (c, "outMode", 1); set (c, "outTrack", 1);
        c.clearKeys(); c.setKeyVel (90, 127); // C's own notes must not appear

        // sanity: the counter must see an allocation it is known to cause
        gCountAllocs = true;
        { auto probe = std::make_unique<int> (1); }
        gCountAllocs = false;
        const bool counterWorks = gAllocs.exchange (0) > 0;

        std::map<int, int> lastVel;
        int ons = 0, own = 0, aOut = 0;
        juce::AudioBuffer<float> audio (2, 512);
        for (int blk = 0; blk < 40; ++blk)
        {
            for (auto* p : { &c, &a, &b }) // consumer first: worst case ordering
            {
                juce::MidiBuffer m;
                m.ensureSize (2048); // like the VST3 wrapper's buffer
                gCountAllocs = blk >= 10; // after warm-up, processBlock must not allocate
                p->processBlock (audio, m);
                gCountAllocs = false;
                if (p == &a) aOut += m.getNumEvents();
                if (p == &c)
                    for (const auto e : m)
                        if (e.getMessage().isNoteOn())
                        {
                            ++ons;
                            lastVel[e.getMessage().getNoteNumber()] = e.getMessage().getVelocity();
                            own += e.getMessage().getNoteNumber() == 90;
                        }
            }
            juce::Thread::sleep (11); // let the round clock advance (512 @ 48k = 10.7 ms)
        }
        const bool ok = ons > 0 && own == 0 && aOut == 0 && lastVel[60] == 100 && lastVel[62] == 20 && lastVel[64] == 70
                        && counterWorks && gAllocs.load() == 0;
        std::printf ("[%s] bus integration: %d note-ons, vel60=%d vel62=%d vel64=%d own=%d, A(off) output events=%d, "
                     "allocations in processBlock after warm-up=%d\n",
                     ok ? "PASS" : "FAIL", ons, lastVel[60], lastVel[62], lastVel[64], own, aOut, gAllocs.load());
        return ok ? 0 : 1;
    }

    AbleChordProcessor p;
    p.apvts.getParameter ("pitchMode")->setValueNotifyingHost (args.contains ("rel") ? 1.0f : 0.0f);
    p.apvts.state.setProperty ("keysView", args.contains ("lp") ? 1 : 0, nullptr);
    int lpLayout = args.contains ("drum") ? 1 : args.contains ("user2") ? 2 : 0;
    for (auto& a : args) if (a.startsWith ("layout=")) lpLayout = a.fromFirstOccurrenceOf ("=", false, false).getIntValue();
    p.apvts.state.setProperty ("lpLayout", lpLayout, nullptr);
    if (args.contains ("lp"))
    {
        p.clearKeys();
        if (args.contains ("drum")) { p.setKeyVel (36, 5); p.setKeyVel (41, 21); p.setKeyVel (70, 45); p.setKeyVel (99, 127); p.setKeyVel (103, 60); }
        else if (lpLayout >= 7) { p.setKeyVel (0, 15); p.setKeyVel (17, 63); p.setKeyVel (34, 60); p.setKeyVel (119, 47); p.setKeyVel (120, 31); }
        else { p.setKeyVel (11, 5); p.setKeyVel (22, 21); p.setKeyVel (33, 45); p.setKeyVel (44, 127); p.setKeyVel (89, 60); p.setKeyVel (91, 9); p.setKeyVel (1, 13); }
    }
    else
    {
        p.setKeyVel (48, 100); p.setKeyVel (52, 70); p.setKeyVel (55, 110); p.setKeyVel (58, 45); p.setKeyVel (62, 90);
    }

    // "layers": three plugins on global track 1 so the layer sidebar has content
    AbleChordProcessor other1, other2;
    if (args.contains ("layers"))
    {
        auto set = [] (AbleChordProcessor& x, const char* id, float v) {
            auto* prm = x.apvts.getParameter (id);
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        };
        p.setPluginName ("Pads static");
        other1.setPluginName ("Pads flash");
        other2.setPluginName ("Kick lights");
        int layer = 3;
        for (auto* x : { &other2, &p, &other1 })
        {
            x->prepareToPlay (48000.0, 512);
            set (*x, "regTrack", 1);
            set (*x, "layer", (float) layer--);
            juce::AudioBuffer<float> a (2, 512);
            juce::MidiBuffer m;
            x->processBlock (a, m); // registers on the track
        }
    }

    if (args.contains ("multi"))
    {
        pt::Pattern pat;
        pat.length = 32;
        const char* names[] = { "Flash", "Sweep", "Base" };
        for (int i = 0; i < 3; ++i)
        {
            pt::Layer l;
            l.name = names[i];
            l.keyVel[(size_t) (11 + i * 11)] = (juce::uint8) (5 + i * 16);
            pat.layers.push_back (l);
        }
        pat.layers[0].fill (0, 1, pat.layers[0].newId());
        pat.layers[0].fill (4, 5, pat.layers[0].newId());
        pat.layers[0].fill (8, 9, pat.layers[0].newId());
        pat.layers[1].fill (2, 7, pat.layers[1].newId());
        pat.layers[1].fill (12, 19, pat.layers[1].newId());
        pat.layers[2].fill (0, 31, pat.layers[2].newId());
        p.setPattern (pat);
        auto* prm = p.apvts.getParameter ("multi");
        prm->setValueNotifyingHost (1.0f);
    }

    for (auto& a : args) // param:<id>=<value>
        if (a.startsWith ("param:"))
            if (auto* prm = p.apvts.getParameter (a.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf ("=", false, false)))
                prm->setValueNotifyingHost (prm->convertTo0to1 (a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (args.contains ("multi"))
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200); // let the editor grow for Multi
    for (auto& a : args)
        if (a.startsWith ("gif="))
            if (auto* ace = dynamic_cast<AbleChordEditor*> (ed.get()))
            {
                ace->importGif (juce::File (a.fromFirstOccurrenceOf ("=", false, false)));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            }
    if (args.contains ("edit")) // open the custom layout editor (copies the current built-in layout)
        if (auto* b = dynamic_cast<juce::Button*> (ed->findChildWithID ("editLayout")))
        {
            b->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (argc > 1 ? argv[1] : "snapshot.png");
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
