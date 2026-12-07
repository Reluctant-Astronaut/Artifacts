// Renders the plugin editor to a PNG with a SIMULATED room profile (for design review only).
#include "../plugin/Source/PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

static rc::Profile fakeProfile()
{
    rc::Profile p; p.name = "KRK V4 (simulated example)"; p.created = "example data"; p.positions = 9;
    const auto& g = p.grid;
    auto bump = [] (double f, double fc, double db, double widthOct) { return db * std::exp (-0.5 * std::pow (std::log2 (f / fc) / widthOct, 2.0)); };
    for (int c = 0; c < 2; ++c)
    {
        rc::ChannelProfile ch;
        std::vector<double> v (g.size());
        for (size_t i = 0; i < g.size(); ++i)
        {
            const double f = g.f[i];
            double d = -10.0 * std::log10 (1.0 + std::pow (58.0 / f, 4.0));             // speaker roll-off
            d += bump (f, 49, 7.5, 0.10) + bump (f, 73.5, 4.0 + c, 0.08) + bump (f, 98, 5.0 - c, 0.09); // room modes
            d += bump (f, 107, -9.0, 0.07) + bump (f, 160 + 12 * c, 3.5, 0.15) + bump (f, 240, -4.0, 0.12);
            d += bump (f, 420, 2.0, 0.3) + bump (f, 1300, -1.5, 0.5) + bump (f, 3200 + 300 * c, 2.0, 0.4);
            d += -0.9 * std::max (0.0, std::log2 (f / 2000.0)) + 0.6 * std::sin (9.0 * std::log2 (f) + c);
            v[i] = d;
        }
        ch.fineDb = v;
        ch.coarseDb = rc::smoothValues (v, g, [] (double) { return 3.0; });
        ch.excessPhase.assign (g.size(), 0.0);
        ch.fLow = 47; ch.delayMs = c == 0 ? 0.21 : 0.0; ch.levelDb = c == 0 ? -0.6 : 0.0;
        p.channels.push_back (ch);
    }
    return p;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/obp_room.png"));
    const bool headphones = argc > 2 && juce::String (argv[2]) == "hp";
    RoomCorrectionProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000, 512);
    proc.prepareToPlay (48000, 512);
    proc.engine.setProfile (fakeProfile());
    if (headphones) proc.apvts.getParameter ("mode")->setValueNotifyingHost (1.0f);
    if (argc > 3)
    {   // demo tweaks so the picture shows the feature
        auto set = [&] (int b, const char* w, float v) { auto* p = proc.apvts.getParameter (RoomCorrectionProcessor::trimId (headphones, b, w)); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        set (1, "Freq", 180.f); set (1, "Gain", -2.0f); set (1, "Q", 1.4f);
        set (3, "Freq", 3500.f); set (3, "Gain", 1.5f); set (3, "Q", 0.8f);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    
    juce::MessageManager::getInstance()->runDispatchLoopUntil (800);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::FileOutputStream os (out);
    if (out.existsAsFile()) { os.setPosition (0); os.truncate(); }
    juce::PNGImageFormat().writeImageToStream (img, os);
    return 0;
}
