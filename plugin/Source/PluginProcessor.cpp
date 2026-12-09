#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray RoomCorrectionProcessor::speakerTargetNames { "Flat", "House", "Harman (in-room)", "Translation", "Hi-Fi Warm" };
const juce::StringArray RoomCorrectionProcessor::headphoneTargetNames { "Harman OE 2018", "Harman OE 2018 (no bass shelf)" };
const juce::StringArray RoomCorrectionProcessor::phaseModeNames { "Linear phase (mixing)", "Low latency (tracking)" };

namespace ids
{
    constexpr auto enabled = "enabled", mode = "mode", spkTarget = "speakerTarget", hpTarget = "headphoneTarget",
                   bass = "bass", tilt = "tilt", phaseMode = "phaseMode", phaseAmount = "phaseAmount",
                   maxBoost = "maxBoost", levelMatch = "levelMatch", output = "output", lowLimit = "lowLimit", source = "source";
}

juce::AudioProcessorValueTreeState::ParameterLayout RoomCorrectionProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::enabled, 1 }, "Correction", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::mode, 1 }, "Listening on", StringArray { "Speakers", "Headphones (NDH 30)" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::spkTarget, 1 }, "Speaker target", speakerTargetNames, 2));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::hpTarget, 1 }, "Headphone target", headphoneTargetNames, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::bass, 1 }, "Bass", NormalisableRange<float> (-6.f, 6.f, 0.1f), 0.f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::tilt, 1 }, "Tilt", NormalisableRange<float> (-1.5f, 1.5f, 0.05f), 0.f,
                                                        AudioParameterFloatAttributes().withLabel ("dB/oct")));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::phaseMode, 1 }, "Filter", phaseModeNames, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::phaseAmount, 1 }, "Bass phase correction", NormalisableRange<float> (0.f, 100.f, 1.f), 100.f,
                                                        AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::maxBoost, 1 }, "Max boost", NormalisableRange<float> (0.f, 10.f, 0.5f), 6.f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::source, 1 }, "Correction from", StringArray { "Our correction", "REW EQ file" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::lowLimit, 1 }, "Correct down to", obp::lowLimitNames(), 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::levelMatch, 1 }, "Level-matched bypass", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, 1 }, "Output", NormalisableRange<float> (-12.f, 6.f, 0.1f), 0.f,
                                                        AudioParameterFloatAttributes().withLabel ("dB")));
    // Tweaks: five bell bands per listening mode, +/-6 dB ("small changes").
    const float defaultHz[] = { 60.f, 200.f, 1000.f, 4000.f, 10000.f };
    const NormalisableRange<float> freqRange (20.f, 20000.f,
        [] (float s, float e, float n) { return s * std::pow (e / s, n); },
        [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); });
    const NormalisableRange<float> qRange (0.3f, 8.f,
        [] (float s, float e, float n) { return s * std::pow (e / s, n); },
        [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); });
    for (bool hp : { false, true })
        for (int b = 0; b < numTrimBands; ++b)
        {
            const String label = String (hp ? "HP" : "Spk") + " tweak " + String (b + 1);
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { trimId (hp, b, "Freq"), 1 }, label + " freq", freqRange, defaultHz[b],
                                                                AudioParameterFloatAttributes().withLabel ("Hz")));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { trimId (hp, b, "Gain"), 1 }, label + " gain", NormalisableRange<float> (-6.f, 6.f, 0.1f), 0.f,
                                                                AudioParameterFloatAttributes().withLabel ("dB")));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { trimId (hp, b, "Q"), 1 }, label + " Q", qRange, 1.0f));
        }
    return { p.begin(), p.end() };
}

RoomCorrectionProcessor::RoomCorrectionProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OBPRoom", createLayout())
{
    for (auto* id : { ids::enabled, ids::mode, ids::spkTarget, ids::hpTarget, ids::bass, ids::tilt, ids::phaseMode,
                      ids::phaseAmount, ids::maxBoost, ids::levelMatch, ids::output, ids::lowLimit, ids::source })
        apvts.addParameterListener (id, this);
    for (bool hp : { false, true })
        for (int b = 0; b < numTrimBands; ++b)
            for (auto* what : { "Freq", "Gain", "Q" })
                apvts.addParameterListener (trimId (hp, b, what), this);
    refreshProfiles();
    // Default to the newest profile, so a fresh insert works straight away.
    juce::File newest;
    for (auto& f : profileFiles) if (newest == juce::File() || f.getLastModificationTime() > newest.getLastModificationTime()) newest = f;
    if (newest.existsAsFile()) selectProfile (newest.getFileNameWithoutExtension());
    startTimerHz (10);
}

RoomCorrectionProcessor::~RoomCorrectionProcessor()
{
    stopTimer();
}

bool RoomCorrectionProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && l.getMainInputChannelSet() == l.getMainOutputChannelSet();
}

void RoomCorrectionProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    pushSettings();
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (obp::latencyFor ((rc::PhaseMode) (int) *apvts.getRawParameterValue (ids::phaseMode), sampleRate));
}

void RoomCorrectionProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    engine.process (buffer, buffer.getNumSamples());
}

void RoomCorrectionProcessor::parameterChanged (const juce::String& id, float)
{
    settingsDirty = true;
    if (id == ids::phaseMode)
        juce::MessageManager::callAsync ([this]
        { setLatencySamples (obp::latencyFor ((rc::PhaseMode) (int) *apvts.getRawParameterValue (ids::phaseMode), currentRate)); });
}

void RoomCorrectionProcessor::timerCallback()
{
    if (settingsDirty.exchange (false)) pushSettings();
}

void RoomCorrectionProcessor::pushSettings()
{
    auto v = [this] (const char* id) { return (double) *apvts.getRawParameterValue (id); };
    obp::EngineSettings s;
    s.headphones = v (ids::mode) > 0.5;
    s.speakerTarget = (rc::Target) (int) v (ids::spkTarget);
    s.headphoneTarget = (int) v (ids::hpTarget) == 0 ? rc::Target::HarmanOE2018 : rc::Target::HarmanOE2018NoBass;
    s.bassDb = v (ids::bass); s.tiltDbPerOct = v (ids::tilt);
    s.phaseMode = (rc::PhaseMode) (int) v (ids::phaseMode);
    s.phaseAmount = v (ids::phaseAmount) / 100.0;
    s.maxBoostDb = v (ids::maxBoost);
    s.lowLimitHz = obp::lowLimitHzFor ((int) v (ids::lowLimit));
    s.useRewEq = v (ids::source) > 0.5;
    s.rewL = rewL; s.rewR = rewR;
    for (int b = 0; b < numTrimBands; ++b)
        s.trim[(size_t) b] = { (double) *apvts.getRawParameterValue (trimId (s.headphones, b, "Freq")),
                               (double) *apvts.getRawParameterValue (trimId (s.headphones, b, "Gain")),
                               (double) *apvts.getRawParameterValue (trimId (s.headphones, b, "Q")) };
    engine.setSettings (s);
    engine.setEnabled (v (ids::enabled) > 0.5);
    engine.setLevelMatch (v (ids::levelMatch) > 0.5);
    engine.setOutputGainDb ((float) v (ids::output));
}

void RoomCorrectionProcessor::resetTrim (bool headphones)
{
    for (int b = 0; b < numTrimBands; ++b)
        for (auto* what : { "Freq", "Gain", "Q" })
            if (auto* p = apvts.getParameter (trimId (headphones, b, what)))
                p->setValueNotifyingHost (p->getDefaultValue());
}

void RoomCorrectionProcessor::loadRewEq (const juce::Array<juce::File>& files)
{
    // One file = both speakers. Two files: the one whose name says right/R goes to the right.
    juce::File l, r;
    for (auto& f : files)
    {
        const auto n = f.getFileNameWithoutExtension().toLowerCase();
        const bool right = n.contains ("right") || n.endsWith (" r") || n.endsWith ("_r") || n.endsWith ("-r") || n.contains ("hoyre") || n.contains ("hřyre");
        if (right && r == juce::File()) r = f; else if (l == juce::File()) l = f; else r = f;
    }
    rewTextL = l.existsAsFile() ? l.loadFileAsString() : juce::String();
    rewTextR = r.existsAsFile() ? r.loadFileAsString() : juce::String();
    rewName = (l.existsAsFile() ? l.getFileName() : juce::String()) + (r.existsAsFile() ? " / " + r.getFileName() : juce::String());
    rewL = rc::parseRewFilters (rewTextL.toStdString());
    rewR = rc::parseRewFilters (rewTextR.toStdString());
    settingsDirty = true;
}

juce::StringArray RoomCorrectionProcessor::getProfileNames() const
{
    juce::StringArray s;
    for (auto& f : profileFiles) s.add (f.getFileNameWithoutExtension());
    return s;
}

void RoomCorrectionProcessor::selectProfile (const juce::String& name)
{
    auto f = obp::profilesDirectory().getChildFile (name + ".json");
    currentProfileFile = f;
    engine.setProfile (obp::loadProfile (f));
}

void RoomCorrectionProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("profile", getCurrentProfileName(), nullptr);
    state.setProperty ("hiddenCurves", hiddenCurves.joinIntoString ("|"), nullptr);
    state.setProperty ("rewName", rewName, nullptr);
    state.setProperty ("rewL", rewTextL, nullptr);
    state.setProperty ("rewR", rewTextR, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void RoomCorrectionProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.isValid()) return;
        apvts.replaceState (state);
        hiddenCurves = juce::StringArray::fromTokens (state.getProperty ("hiddenCurves").toString(), "|", "");
        hiddenCurves.removeEmptyStrings();
        rewName = state.getProperty ("rewName").toString();
        rewTextL = state.getProperty ("rewL").toString(); rewTextR = state.getProperty ("rewR").toString();
        rewL = rc::parseRewFilters (rewTextL.toStdString()); rewR = rc::parseRewFilters (rewTextR.toStdString());
        const auto name = state.getProperty ("profile").toString();
        if (name.isNotEmpty()) selectProfile (name);
        settingsDirty = true;
    }
}

juce::AudioProcessorEditor* RoomCorrectionProcessor::createEditor() { return new RoomCorrectionEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RoomCorrectionProcessor(); }
