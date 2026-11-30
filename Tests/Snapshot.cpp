// Renders the plugin editor to a PNG so the layout can be checked without a DAW.
// Usage: AbleChordShot out.png [rel] [lp] [drum]
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 2; i < argc; ++i) args.add (argv[i]);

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
