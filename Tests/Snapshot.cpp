// Renders the plugin editor to a PNG so the layout can be checked without a DAW.
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    AbleChordProcessor p;
    p.apvts.getParameter ("pitchMode")->setValueNotifyingHost (argc > 2 ? 1.0f : 0.0f);
    p.setKeyVel (48, 100); p.setKeyVel (52, 70); p.setKeyVel (55, 110); p.setKeyVel (58, 45); p.setKeyVel (62, 90);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f (argc > 1 ? argv[1] : "snapshot.png");
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
