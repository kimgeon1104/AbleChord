// Renders the plugin editor to a PNG so the layout can be checked without a DAW.
// Usage: AbleChordShot out.png [rel] [lp] [drum]
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 2; i < argc; ++i) args.add (argv[i]);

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
        set (c, "outMode", 1); set (c, "outTrack", 1);
        c.clearKeys(); c.setKeyVel (90, 127); // C's own notes must not appear

        std::map<int, int> lastVel;
        int ons = 0, own = 0;
        juce::AudioBuffer<float> audio (2, 512);
        for (int blk = 0; blk < 40; ++blk)
        {
            for (auto* p : { &c, &a, &b }) // consumer first: worst case ordering
            {
                juce::MidiBuffer m;
                p->processBlock (audio, m);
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
        const bool ok = ons > 0 && own == 0 && lastVel[60] == 100 && lastVel[62] == 20 && lastVel[64] == 70;
        std::printf ("[%s] bus integration: %d note-ons, vel60=%d vel62=%d vel64=%d own=%d\n", ok ? "PASS" : "FAIL", ons,
                     lastVel[60], lastVel[62], lastVel[64], own);
        return ok ? 0 : 1;
    }

    AbleChordProcessor p;
    p.apvts.getParameter ("pitchMode")->setValueNotifyingHost (args.contains ("rel") ? 1.0f : 0.0f);
    p.apvts.state.setProperty ("keysView", args.contains ("lp") ? 1 : 0, nullptr);
    p.apvts.state.setProperty ("lpLayout", args.contains ("drum") ? 1 : 0, nullptr);
    if (args.contains ("lp"))
    {
        p.clearKeys();
        if (args.contains ("drum")) { p.setKeyVel (36, 5); p.setKeyVel (41, 21); p.setKeyVel (70, 45); p.setKeyVel (99, 127); }
        else { p.setKeyVel (11, 5); p.setKeyVel (22, 21); p.setKeyVel (33, 45); p.setKeyVel (44, 127); p.setKeyVel (89, 60); }
    }
    else
    {
        p.setKeyVel (48, 100); p.setKeyVel (52, 70); p.setKeyVel (55, 110); p.setKeyVel (58, 45); p.setKeyVel (62, 90);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (argc > 1 ? argv[1] : "snapshot.png");
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
