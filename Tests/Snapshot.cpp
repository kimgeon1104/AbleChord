// Renders the plugin editor to a PNG so the layout can be checked without a DAW.
// Usage: AbleChordShot out.png [rel] [lp] [drum]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdlib>
#include <new>

// Allocation counter for the real-time check: counts operator new while gCountAllocs is set.
static std::atomic<bool> gCountAllocs { false };
static std::atomic<int> gAllocs { 0 };
void* operator new (std::size_t n)
{
    if (gCountAllocs.load (std::memory_order_relaxed)) ++gAllocs;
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
