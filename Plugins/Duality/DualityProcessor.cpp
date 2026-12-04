#include "DualityProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    String pctText (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; }
    String hzText (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz"; }

    struct Program { const char* name; std::vector<std::pair<const char*, float>> values; };
    const std::vector<Program>& programs()
    {
        static const std::vector<Program> list {
            { "Duality", {} },
            { "Vocal Plate", { { "pdecay", 2.2f }, { "pdamp", 0.35f }, { "ppre", 25.0f } } },
            { "Abbey Road Plate", { { "pdecay", 2.4f }, { "pdamp", 0.3f }, { "ppre", 30.0f }, { "plowcut", 600.0f }, { "phighcut", 10000.0f } } },
            { "Short Bright Plate", { { "pdecay", 1.1f }, { "pdamp", 0.15f }, { "ppre", 10.0f }, { "plowcut", 200.0f } } },
            { "Ballad Plate", { { "pdecay", 3.8f }, { "pdamp", 0.45f }, { "ppre", 60.0f }, { "pduck", 0.4f } } },
            { "Dark Ducked Plate", { { "pdecay", 3.0f }, { "pdamp", 0.75f }, { "ppre", 40.0f }, { "pduck", 0.6f }, { "phighcut", 7000.0f } } },
        };
        return list;
    }

    // two-pole filters from the RBJ cookbook
    template <typename BQ> void designLP (BQ& f, double sr, double fc, double q)
    {
        const double w = MathConstants<double>::twoPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        f.b0 = (1.0 - c) * 0.5 / a0; f.b1 = (1.0 - c) / a0; f.b2 = f.b0; f.a1 = -2.0 * c / a0; f.a2 = (1.0 - al) / a0;
    }
    template <typename BQ> void designHP (BQ& f, double sr, double fc, double q)
    {
        const double w = MathConstants<double>::twoPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        f.b0 = (1.0 + c) * 0.5 / a0; f.b1 = -(1.0 + c) / a0; f.b2 = f.b0; f.a1 = -2.0 * c / a0; f.a2 = (1.0 - al) / a0;
    }
}

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout DualityProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (pctText);
    auto unit = NormalisableRange<float> (0.0f, 1.0f, 0.001f);
    auto skewed = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi, 0.0f); r.setSkewForCentre (centre); return r; };

    // Plate (Object)
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "pdecay", 2 }, "Plate Decay", skewed (0.3f, 8.0f, 2.0f), 2.2f,
        AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 2 : 1) + " s"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "pdamp", 2 }, "Plate Damping", unit, 0.35f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ppre", 2 }, "Plate Pre-delay", skewed (0.0f, 250.0f, 40.0f), 20.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "plowcut", 2 }, "Plate Low Cut", skewed (20.0f, 1000.0f, 150.0f), 150.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "phighcut", 2 }, "Plate High Cut", skewed (2000.0f, 20000.0f, 8000.0f), 11000.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "pduck", 2 }, "Plate Duck", unit, 0.25f, pct));   // (a vocal plate: clear of the voice)

    // The point between the two
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "perspective", 1 }, "Perspective", StringArray { "Object", "Kensho", "Subject" }, 1));

    // Output
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    // the words (ARA): Echo and Throw, the effects of the Focus keys on the words they are put on
    auto signedPct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { return std::abs (v) < 0.02f ? String ("0") : (v < 0 ? "dark " : "bright ") + String (roundToInt (std::abs (v) * 100.0f)); });
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "esync", 1 }, "Echo Sync", StringArray { "Off", "On" }, 1));   // (two-step choices, not bools: a bool keeps an in-between value a host sets, and a saved state then does not restore it)
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "etime", 1 }, "Echo Time", skewed (20.0f, 2000.0f, 300.0f), 375.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    {
        StringArray notes; for (auto* n : DualityParams::noteNames) notes.add (n);
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "enote", 1 }, "Echo Note", notes, 5));
    }
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "efb", 1 }, "Echo Feedback", NormalisableRange<float> (0.0f, 0.95f, 0.001f), 0.35f, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "etype", 1 }, "Echo Type", StringArray { "Tape", "Ping-Pong", "Wide", "Bounce", "Scatter", "Centre Out" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "etone", 1 }, "Echo Tone", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), -0.3f, signedPct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "eamt", 1 }, "Echo Amount", unit, 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "tfreeze", 1 }, "Space Freeze", StringArray { "Off", "On" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tdecay", 1 }, "Space Decay", skewed (0.5f, 20.0f, 4.0f), 4.5f,
        AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 1 : 0) + " s"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tpre", 1 }, "Space Pre-delay", skewed (0.0f, 250.0f, 50.0f), 20.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tsize", 1 }, "Space Size", NormalisableRange<float> (0.6f, 1.4f, 0.001f), 1.3f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ttone", 1 }, "Space Tone", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, signedPct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tamt", 1 }, "Space Amount", unit, 0.5f, pct));
    // Double: a second take of the word
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "dtime", 1 }, "Double Timing", skewed (5.0f, 120.0f, 35.0f), 25.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ddetune", 1 }, "Double Detune", NormalisableRange<float> (0.0f, 40.0f, 0.1f), 12.0f,
        AudioParameterFloatAttributes().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ct"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "dvoices", 1 }, "Double Voices", StringArray { "One", "Two" }, 1));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "dspread", 1 }, "Double Spread", unit, 0.6f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "damt", 1 }, "Double Amount", unit, 0.6f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "dfade", 1 }, "Double Fade", skewed (0.05f, 2.0f, 0.4f), 0.3f,
        AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; })));
    // EQ: three bands on the word's echoes (and its Space and Double)
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qlowg", 1 }, "EQ Low", NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qlowf", 1 }, "EQ Low Freq", skewed (40.0f, 800.0f, 180.0f), 120.0f, AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qmidg", 1 }, "EQ Mid", NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qmidf", 1 }, "EQ Mid Freq", skewed (200.0f, 6000.0f, 1200.0f), 1000.0f, AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qhighg", 1 }, "EQ High", NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qhighf", 1 }, "EQ High Freq", skewed (1500.0f, 16000.0f, 5000.0f), 8000.0f, AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "qmidq", 1 }, "EQ Mid Q", skewed (0.3f, 6.0f, 1.2f), 0.7f));
    {
        StringArray names; for (auto& pr : DualityParams::eqPresets) names.add (pr.name);
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "qpreset", 1 }, "EQ Preset", names, 0));
    }

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", unit, 0.25f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    return { p.begin(), p.end() };
}

DualityProcessor::DualityProcessor()
    : ArtifactsProcessor (BusesProperties()
                            .withInput  ("Input",  AudioChannelSet::stereo(), true)
                            .withOutput ("Output", AudioChannelSet::stereo(), true),
                          createLayout(), "Duality")
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pDecay = get ("pdecay"); pDamp = get ("pdamp"); pPre = get ("ppre"); pLow = get ("plowcut"); pHigh = get ("phighcut");
    pDuck = get ("pduck"); pPersp = get ("perspective"); pWidth = get ("width"); pMix = get ("mix"); pOutput = get ("output");
    for (int i = 0; i < DualityParams::numShared; ++i) own[(size_t) i] = get (DualityParams::sharedIDs[i]);
    testGates = SystemStats::getEnvironmentVariable ("DUALITY_TEST_GATES", "-1").getIntValue();
    for (auto& m : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("DUALITY_TEST_MARKS", ""), ",", ""))
    {
        const auto range = m.upToFirstOccurrenceOf (":", false, false);
        testMarks.push_back ({ range.upToFirstOccurrenceOf ("-", false, false).getDoubleValue(),
                               range.fromFirstOccurrenceOf ("-", false, false).getDoubleValue(),
                               m.fromFirstOccurrenceOf (":", false, false).getIntValue() });
    }
    if (! testMarks.empty()) testGates = 0;
    // your default for the EMT-140 (set from its menu), if you made one: every new Duality starts with it (a project
    // that is opened brings back its own afterwards)
    if (testGates < 0)
        if (auto x = parseXML (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Reluctant Astronaut")
                                   .getChildFile ("Duality").getChildFile ("Duality presets.xml")))
            for (auto* e : x->getChildWithTagNameIterator ("Default"))
                if (e->getIntAttribute ("effect", -1) == 10)
                {
                    static const char* const ids[] = { "pdecay", "pdamp", "ppre", "plowcut", "phighcut", "pduck", "width" };
                    const auto v = StringArray::fromTokens (e->getStringAttribute ("values"), " ", "");
                    for (int i = 0; i < 7 && i < v.size(); ++i)
                        if (auto* prm = apvts.getParameter (ids[i])) prm->setValueNotifyingHost (prm->convertTo0to1 (v[i].getFloatValue()));
                }
    pointParamsAt (own);
}

void DualityProcessor::pointParamsAt (const ParamSet& p)
{
    pDecay = p[0]; pDamp = p[1]; pPre = p[2]; pLow = p[3]; pHigh = p[4]; pDuck = p[5]; pPersp = p[6]; pWidth = p[7]; pMix = p[8]; pOutput = p[9];
    cur = p;
}

bool DualityProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    // stereo out (from mono or stereo), or mono in and out: a mono vocal track in Cubase, where Duality is often an ARA extension
    return (out == AudioChannelSet::stereo() && (in == AudioChannelSet::stereo() || in == AudioChannelSet::mono()))
        || (out == AudioChannelSet::mono() && in == AudioChannelSet::mono());
}

//==============================================================================
void DualityProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, 1 };
    preDelay.setMaximumDelayInSamples ((int) std::ceil (0.26 * sampleRate) + 8);
    preDelay.prepare (spec);
    plate.prepare (sampleRate);
    for (auto* f : { &hp[0], &hp[1], &lp[0], &lp[1] }) f->reset();
    appliedLow = appliedHigh = -1.0f;
    duckEnv = -100.0f; duckGain = 1.0f; duckHold = 0;
    deSplit.reset(); designLP (deSplit, sampleRate, 4500.0, 0.7071);
    for (int c = 0; c < 2; ++c)   // the EMT 140's own voice: measured, within 2 dB in every octave from 63 Hz to 12 kHz
    {
        voiceHP[c].reset(); voiceLP[c].reset();
        designHP (voiceHP[c], sampleRate, 230.0, 0.6);
        designLP (voiceLP[c], sampleRate, jmin (2100.0, sampleRate * 0.45), 0.6);
    } deHi = deLo = 0.0f; deGain = 1.0f;

    sPre.reset (sampleRate, 0.08); sWidth.reset (sampleRate, 0.05); sMix.reset (sampleRate, 0.05);
    sOut.reset (sampleRate, 0.03); gPlate.reset (sampleRate, 0.08); sLow.reset (sampleRate, 0.05); sHigh.reset (sampleRate, 0.05);
    sPre.setCurrentAndTargetValue (pPre->load() * 0.001f * (float) sr);
    sWidth.setCurrentAndTargetValue (pWidth->load()); sMix.setCurrentAndTargetValue (pMix->load());
    sOut.setCurrentAndTargetValue (Decibels::decibelsToGain (pOutput->load()));
    sLow.setCurrentAndTargetValue (pLow->load()); sHigh.setCurrentAndTargetValue (pHigh->load());
    const bool on = roundToInt (pPersp->load()) <= 1;
    gPlate.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
    plateRunning = on;
    updateFilters (pLow->load(), pHigh->load());

    dryBuf.setSize (2, samplesPerBlock); wetBuf.setSize (2, samplesPerBlock);
   #if JucePlugin_Enable_ARA
    prepareToPlayForARA (sampleRate, samplesPerBlock, getMainBusNumOutputChannels(), getProcessingPrecision());
   #endif
    send.assign ((size_t) samplesPerBlock, 0.0f);
    // the words' effects: their voices
    fxSampleRate = sampleRate;
    for (auto& v : throwVoices)
    {
        v.hall.prepare (sampleRate, 1.5f);
        v.holdGain.assign ((size_t) samplesPerBlock, 1.0f); v.hold = 0;
        v.esLp = 0;
        for (auto* b : { &v.send, &v.outL, &v.outR }) b->assign ((size_t) samplesPerBlock, 0.0f);
        v.pre.assign ((size_t) (0.3 * sampleRate) + 4, 0.0f); v.preW = 0;
        v.env = v.hpz = 0; v.lp[0] = v.lp[1] = v.hp[0] = v.hp[1] = 0; v.used = false;
    }
    for (auto& v : echoVoices)
    {
        v.echo.prepare ((int) (4.5 * sampleRate));
        v.send.assign ((size_t) samplesPerBlock, 0.0f);
        v.env = 0; v.used = false;
    }
    for (auto& v : doubleVoices)
    {
        v.dbl.prepare (sampleRate);
        v.send.assign ((size_t) samplesPerBlock, 0.0f);
        v.env = 0; v.used = false;
    }
    fxRet = 0;
    fxDuck.assign ((size_t) samplesPerBlock, 1.0f);
    duckEnvDb = duckPeakDb = -120.0f; duckNow = 1.0f;
    setLatencySamples (0);
}

void DualityProcessor::updateFilters (float lowCut, float highCut)
{
    if (std::abs (lowCut - appliedLow) < 0.05f && std::abs (highCut - appliedHigh) < 1.0f) return;
    appliedLow = lowCut; appliedHigh = highCut;
    const double nyq = sr * 0.45;
    // fourth-order Butterworth: two sections with Q 0.541 and 1.307
    designHP (hp[0], sr, lowCut, 0.5412); designHP (hp[1], sr, lowCut, 1.3066);
    designLP (lp[0], sr, jmin ((double) highCut, nyq), 0.5412); designLP (lp[1], sr, jmin ((double) highCut, nyq), 1.3066);
}

//==============================================================================
void DualityProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 1) return;
   #if JucePlugin_Enable_ARA
    if (isBoundToARA())
    {
        // an extension on the vocal event: the vocal is Duality's own playback of the event, not the track's input
        AudioPlayHead::PositionInfo pos;
        if (auto* ph = getPlayHead()) if (auto p = ph->getPosition()) pos = *p;
        processBlockForARA (buffer, isRealtime(), pos);
        araTime.store (pos.getTimeInSeconds().orFallback (-1.0));
        araPlaying.store (pos.getIsPlaying());

        // the plate plays with its track's settings, the ones the Lower Zone editor (another instance) sets
        ParamSet use = own;
        if (auto* renderer = getPlaybackRenderer<DualityARA::PlaybackRenderer>(); renderer != nullptr && ! renderer->getPlaybackRegions().empty())
        {
            auto* seq = renderer->getPlaybackRegions().front()->getRegionSequence();
            if (araDoc == nullptr)
                araDoc = ARADocumentControllerSpecialisation::getSpecialisedDocumentController<DualityARA::DocumentController> (renderer->getDocumentController());
            if (seq != araTrack || araSettings == nullptr)
            {
                float init[DualityParams::numShared]; for (int i = 0; i < DualityParams::numShared; ++i) init[i] = own[(size_t) i]->load();
                if (auto* st = araDoc != nullptr ? araDoc->settingsFor (seq, seq, init, false) : nullptr) { araSettings = st; araTrack = seq; }
            }
            if (araSettings != nullptr && araTrack == seq)
                for (int i = 0; i < DualityParams::numShared; ++i) use[(size_t) i] = &araSettings->v[(size_t) i];
            if (araDoc != nullptr)
            {
                araDoc->songTime.store (pos.getTimeInSeconds().orFallback (-1.0));
                araDoc->playing.store (pos.getIsPlaying());
                if (auto b = pos.getBpm()) araDoc->bpm.store (*b);
            }
        }
        pointParamsAt (use);
        blockPos = pos;
        wordsBound = true;
    }
    else
    {
        pointParamsAt (own);
        wordsBound = false;
    }
   #endif
    if (testGates >= 0) { wordsBound = true; blockPos = {}; blockPos.setBpm (120.0); }
    if (buffer.getNumChannels() == 1)
    {
        // mono in and out: the plate runs in stereo as always, and is folded back to one channel
        if (monoBuf.getNumSamples() < n) monoBuf.setSize (2, n, false, false, true);
        AudioBuffer<float> st (monoBuf.getArrayOfWritePointers(), 2, n);
        st.copyFrom (0, 0, buffer, 0, 0, n); st.copyFrom (1, 0, buffer, 0, 0, n);
        if (wordsBound) wordSends (st, n);
        processStereo (st);
        if (wordsBound) wordReturns (st, n);
        buffer.copyFrom (0, 0, st, 0, 0, n); buffer.addFrom (0, 0, st, 1, 0, n); buffer.applyGain (0, 0, n, 0.5f);
        safetyNet (buffer, n);
        return;
    }
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    if (wordsBound) wordSends (buffer, n);
    processStereo (buffer);
    if (wordsBound) wordReturns (buffer, n);
    safetyNet (buffer, n);
}

// the safety net (see DualityProcessor.h): +24 dBFS is never music
void DualityProcessor::safetyNet (AudioBuffer<float>& buffer, int n)
{
    bool broken = false;
    for (int c = 0; c < buffer.getNumChannels() && ! broken; ++c)
    {
        const float* p = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i) if (! (std::abs (p[i]) < 16.0f)) { broken = true; break; }   // (a NaN fails this too)
    }
    if (broken)
    {
        buffer.clear(); resetEffects(); safetyResets.fetch_add (1);
       #if JucePlugin_Enable_ARA
        if (araDoc != nullptr) araDoc->safetyResets.fetch_add (1);
       #endif
    }
}

void DualityProcessor::resetEffects()
{
    plate.reset();
    for (auto& v : throwVoices)
    {
        v.hall.reset(); std::fill (v.pre.begin(), v.pre.end(), 0.0f);
        v.env = v.hpz = v.esLp = v.hold = 0; v.lp[0] = v.lp[1] = v.hp[0] = v.hp[1] = 0; v.weq.reset();
    }
    for (auto& v : echoVoices) { v.echo.prepare ((int) v.echo.l.size()); v.env = 0; v.weq.reset(); }
    for (auto& v : doubleVoices) { v.dbl.reset(); v.env = 0; v.weq.reset(); }
}

//==============================================================================
// The words' effects. Each marked word feeds its effects while it is sung (with a breath before and after, so its
// consonants are in), each in a voice of its own with the word's own settings: Throw into a plate, Echo into a delay;
// their tails ring on past the word, and a word's tail goes on while the next marked words start in other voices.
void DualityProcessor::wordSends (AudioBuffer<float>& dry, int n)
{
    using namespace DualityParams;
    for (auto& v : throwVoices)
    {
        if ((int) v.send.size() < n) for (auto* b : { &v.send, &v.outL, &v.outR }) b->resize ((size_t) n, 0.0f);   // (a host that grew the block)
        std::fill (v.send.begin(), v.send.begin() + n, 0.0f);
    }
    for (auto& v : echoVoices)
    {
        if ((int) v.send.size() < n) v.send.resize ((size_t) n, 0.0f);
        std::fill (v.send.begin(), v.send.begin() + n, 0.0f);
    }
    for (auto& v : doubleVoices)
    {
        if ((int) v.send.size() < n) v.send.resize ((size_t) n, 0.0f);
        std::fill (v.send.begin(), v.send.begin() + n, 0.0f);
    }
   #if JucePlugin_Enable_ARA
    auto* renderer = getPlaybackRenderer<DualityARA::PlaybackRenderer>();
    if (renderer != nullptr && araDoc != nullptr && blockPos.getIsPlaying() && testGates < 0)
    {
        const int64 s0 = blockPos.getTimeInSamples().orFallback (0);
        const double rate = fxSampleRate;
        // where each marked word is in this block: 1 in its voices' gates (their send buffers, for now) while it sounds
        for (auto* region : renderer->getPlaybackRegions())
        {
            const auto onTimeline = region->getSampleRange (rate, ARAPlaybackRegion::IncludeHeadAndTail::no);
            const auto block = Range<int64>::withStartAndLength (s0, n).getIntersectionWith (onTimeline);
            if (block.isEmpty()) continue;
            auto marks = araDoc->marksOf (region->getAudioModification()->getAudioSource()->getPersistentID());
            if (marks == nullptr || marks->empty()) continue;
            const double startInSource = region->getStartInAudioModificationTime();
            const double before = 0.06, after = 0.12;   // a breath before (its first consonant) and after (its last)
            const double tFirst = (double) (block.getStart() - onTimeline.getStart()) / rate + startInSource;
            const double tLast = (double) (block.getEnd() - onTimeline.getStart()) / rate + startInSource;
            auto first = std::lower_bound (marks->begin(), marks->end(), tFirst - after, [] (const auto& m, double t) { return m.t1 < t; });
            for (auto m = first; m != marks->end() && m->t0 - before <= tLast; ++m)
            {
                // the samples of this block where the word sounds
                const int64 a = jmax (block.getStart(), onTimeline.getStart() + (int64) std::ceil ((m->t0 - before - startInSource) * rate));
                const int64 b = jmin (block.getEnd(), onTimeline.getStart() + (int64) std::ceil ((m->t1 + after - startInSource) * rate));
                if (a >= b) continue;
                if (m->effects >> throwFx & 1)
                {
                    auto& v = throwVoices[(size_t) m->throwVoice];
                    std::fill (v.send.begin() + (a - s0), v.send.begin() + (b - s0), 1.0f);
                    v.set = m->thr; v.used = true; v.eqOn = (m->effects >> eqFx & 1) != 0; v.eqSet = m->eq;
                }
                if (m->effects >> echoFx & 1)
                {
                    auto& v = echoVoices[(size_t) m->echoVoice];
                    std::fill (v.send.begin() + (a - s0), v.send.begin() + (b - s0), 1.0f);
                    v.set = m->echo; v.used = true; v.eqOn = (m->effects >> eqFx & 1) != 0; v.eqSet = m->eq;
                }
                if (m->effects >> doubleFx & 1)
                {
                    auto& v = doubleVoices[(size_t) m->doubleVoice];
                    std::fill (v.send.begin() + (a - s0), v.send.begin() + (b - s0), 1.0f);
                    v.set = m->dbl; v.used = true; v.eqOn = (m->effects >> eqFx & 1) != 0; v.eqSet = m->eq;
                }
            }
        }
    }
   #endif
    if (testGates >= 0)   // (the offline tests: every sample a marked word, or the given marks; the knobs' settings)
    {
        int nt = 0, ne = 0, nd = 0;
        auto feed = [&] (int effects, int a, int b)
        {
            std::array<float, 8> eqNow {}; for (int k = 0; k < numEq; ++k) eqNow[(size_t) k] = P (eqSet[k]);
            const bool eqOn = (effects >> eqFx & 1) != 0;
            if (effects >> throwFx & 1)
            {
                auto& t = throwVoices[(size_t) (nt++ % voices)];
                for (int k = 0; k < numThrow; ++k) t.set[(size_t) k] = P (throwSet[k]);
                std::fill (t.send.begin() + a, t.send.begin() + b, 1.0f); t.used = true; t.eqOn = eqOn; t.eqSet = eqNow;
            }
            if (effects >> echoFx & 1)
            {
                auto& e = echoVoices[(size_t) (ne++ % voices)];
                for (int k = 0; k < numEcho; ++k) e.set[(size_t) k] = P (echoSet[k]);
                std::fill (e.send.begin() + a, e.send.begin() + b, 1.0f); e.used = true; e.eqOn = eqOn; e.eqSet = eqNow;
            }
            if (effects >> doubleFx & 1)
            {
                auto& d = doubleVoices[(size_t) (nd++ % voices)];
                for (int k = 0; k < numDouble; ++k) d.set[(size_t) k] = P (doubleSet[k]);
                std::fill (d.send.begin() + a, d.send.begin() + b, 1.0f); d.used = true; d.eqOn = eqOn; d.eqSet = eqNow;
            }
        };
        if (testMarks.empty()) feed (testGates, 0, n);
        else
            for (auto& m : testMarks)
            {
                const int64 a = (int64) ((m.t0 - 0.06) * fxSampleRate) - testPos, b = (int64) ((m.t1 + 0.12) * fxSampleRate) - testPos;
                if (b > 0 && a < n) feed (m.effects, (int) std::max<int64> (0, a), (int) std::min<int64> (n, b));
                else { if (m.effects >> throwFx & 1) ++nt; if (m.effects >> echoFx & 1) ++ne; if (m.effects >> doubleFx & 1) ++nd; }
            }
        testPos += n;
    }
    // the gates open in 15 ms and close in 60 ms (no clicks where a word is cut), and carry the voice
    const float* l = dry.getReadPointer (0); const float* r = dry.getReadPointer (1);
    const float att = 1.0f - std::exp (-1.0f / (0.015f * (float) fxSampleRate)), rel = 1.0f - std::exp (-1.0f / (0.060f * (float) fxSampleRate));
    auto gate = [&] (std::vector<float>& send, float& env, float release)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = send[(size_t) i];
            env += (g > env ? att : release) * (g - env);
            send[(size_t) i] = 0.5f * (l[i] + r[i]) * env;
        }
    };
    // while a throw's word sounds (from its gate, before the voice) the throw is not ducked: it is heard with the word
    {
        const float hA = 1.0f - std::exp (-1.0f / (0.030f * (float) fxSampleRate)), hR = 1.0f - std::exp (-1.0f / (0.350f * (float) fxSampleRate));
        for (auto& v : throwVoices)
        {
            if (! v.used) continue;
            if ((int) v.holdGain.size() < n) v.holdGain.resize ((size_t) n, 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const float g = v.send[(size_t) i];
                v.hold += (g > v.hold ? hA : hR) * (g - v.hold);
                v.holdGain[(size_t) i] = v.hold;   // 1 while its word sounds (and a moment after)
            }
        }
    }
    for (auto& v : throwVoices) if (v.used) gate (v.send, v.env, rel);
    // (where each echo's word begins in this block, for the patterns: they count the repeats from there)
    for (auto& v : echoVoices)
        if (v.used)
        {
            v.onsetAt = -1;
            for (int i = 0; i < n; ++i)
            {
                const float g = v.send[(size_t) i];
                if (g > 0.5f && v.echo.prevGate <= 0.5f && v.onsetAt < 0) v.onsetAt = i;
                v.echo.prevGate = g;
            }
        }
    for (auto& v : echoVoices)  if (v.used) gate (v.send, v.env, rel);
    // a double lets go of its word slowly (Fade): it fades as a second singer would, not cut where the word ends
    for (auto& v : doubleVoices)
        if (v.used) gate (v.send, v.env, 1.0f - std::exp (-3.0f / (jlimit (0.05f, 2.0f, v.set[5] > 0.0f ? v.set[5] : 0.4f) * (float) fxSampleRate)));
    // and the doubles are sung into the voice itself, before the plate: they ring in the EMT as the word does
    {
        const bool on = roundToInt (P (perspective)) >= 1;
        const float fadeC = 1.0f - std::exp (-1.0f / (0.05f * (float) fxSampleRate));
        const float r0 = dblRet; float r1 = dblRet;
        for (int i = 0; i < n; ++i) r1 += fadeC * ((on ? 1.0f : 0.0f) - r1);
        dblRet = r1;
        float* dL = dry.getWritePointer (0); float* dR = dry.getWritePointer (1);
        for (auto& v : doubleVoices)
        {
            if (! v.used) continue;
            const auto& st = v.set;   // timing ms, detune cents, voices (0 one, 1 two), spread, amount, fade s
            const float amt = jlimit (0.0f, 1.0f, st[4]);
            if ((int) v.outL.size() < n) { v.outL.resize ((size_t) n); v.outR.resize ((size_t) n); }
            std::fill (v.outL.begin(), v.outL.begin() + n, 0.0f); std::fill (v.outR.begin(), v.outR.begin() + n, 0.0f);
            v.dbl.process (v.send.data(), v.outL.data(), v.outR.data(), n, st[0], st[1], st[2] > 0.5f, st[3], 1.6f * std::pow (amt, 1.3f));
            if (v.eqOn) v.weq.set (v.eqSet, fxSampleRate);
            for (int i = 0; i < n; ++i)
            {
                float a = v.outL[(size_t) i], b = v.outR[(size_t) i];
                if (v.eqOn) { a = v.weq.process (0, a); b = v.weq.process (1, b); }
                const float k = r0 + (r1 - r0) * (float) (i + 1) / (float) n;
                dL[i] += a * k; dR[i] += b * k;
            }
        }
    }

    // the duck: how close the voice is to its own recent loudness (0 dB under: fully ducked; 20 dB under: free)
    if ((int) fxDuck.size() < n) fxDuck.resize ((size_t) n, 1.0f);
    const float envA = std::exp (-1.0f / (0.005f * (float) fxSampleRate)), envR = std::exp (-1.0f / (0.120f * (float) fxSampleRate));
    const float peakR = std::exp (-1.0f / (3.0f * (float) fxSampleRate));
    const float gA = 1.0f - std::exp (-1.0f / (0.030f * (float) fxSampleRate)), gR = 1.0f - std::exp (-1.0f / (0.300f * (float) fxSampleRate));
    for (int i = 0; i < n; ++i)
    {
        const float lv = Decibels::gainToDecibels (std::abs (0.5f * (l[i] + r[i])), -120.0f);
        duckEnvDb = lv > duckEnvDb ? lv + envA * (duckEnvDb - lv) : lv + envR * (duckEnvDb - lv);
        duckPeakDb = jmax (duckEnvDb, duckPeakDb * peakR + (1.0f - peakR) * duckEnvDb - 0.0f);
        const float closeness = jlimit (0.0f, 1.0f, (duckEnvDb - (duckPeakDb - 20.0f)) / 20.0f);
        const float target = duckEnvDb < -60.0f ? 1.0f : 1.0f - closeness;   // 1 = free, 0 = fully ducked
        duckNow += (target < duckNow ? gA : gR) * (target - duckNow);
        fxDuck[(size_t) i] = duckNow;
    }
}

float DualityProcessor::Echo::read (const std::vector<float>& b, float d) const
{
    // (a windowed sinc between samples, SincRead.h: the tape's wow and flutter sway the delay, and a straight line
    // between samples would put a buzz on the highs as it does; every index kept inside the buffer - one past its end,
    // once, was the noise storm)
    if (! std::isfinite (d)) return 0.0f;
    return SincRead::read (b, w, juce::jlimit (12.0, (double) b.size() - 12.0, (double) d));
}

void DualityProcessor::wordReturns (AudioBuffer<float>& out, int n)
{
    using namespace DualityParams;
    const double rate = fxSampleRate;
    const bool on = roundToInt (P (perspective)) >= 1;   // Kensho and Subject: the words are heard
    const float og = Decibels::decibelsToGain (P (output));
    const float fade = 1.0f - std::exp (-1.0f / (0.05f * (float) rate));
    float* oL = out.getWritePointer (0); float* oR = out.getWritePointer (1);
    auto tone = [rate] (float t, float& lpHz, float& hpHz)
    {
        lpHz = (float) jmin (rate * 0.45, 18000.0 * std::pow (2.0, jmin (0.0f, t) * 3.3));   // dark: down to ~1.8 kHz
        hpHz = (float) (40.0 * std::pow (2.0, jmax (0.0f, t) * 4.0));                        // bright: up to ~640 Hz
    };
    auto coef = [rate] (float hz) { return 1.0f - (float) std::exp (-MathConstants<double>::twoPi * hz / rate); };
    // (the returns fade in and out with the perspective, all voices together)
    const float retStart = fxRet;
    float retEnd = fxRet;
    for (int i = 0; i < n; ++i) retEnd += fade * ((on ? 1.0f : 0.0f) - retEnd);
    auto ret = [&] (int i) { return retStart + (retEnd - retStart) * (float) (i + 1) / (float) n; };
    fxRet = retEnd;

    // Throw: pre-delay, a softened "s", then its own hall (Size, Decay, or Freeze: a tail that hangs on; Tone: how fast
    // its highs die); ducked under the voice, so it blooms in the gap after the word
    const float throwDuck = Decibels::decibelsToGain (-10.0f);
    for (auto& v : throwVoices)
    {
        if (! v.used) continue;
        const auto& st = v.set;   // freeze, decay, pre-delay, size, tone, amount
        const int pre = jlimit (0, (int) v.pre.size() - 2, (int) (st[2] * 0.001 * rate));
        const float hpc = coef (300.0f), esc = coef (6500.0f);
        for (int i = 0; i < n; ++i)
        {
            v.pre[(size_t) v.preW] = v.send[(size_t) i];
            int rd = v.preW - pre; if (rd < 0) rd += (int) v.pre.size();
            if (++v.preW >= (int) v.pre.size()) v.preW = 0;
            float x = v.pre[(size_t) rd];
            v.hpz += hpc * (x - v.hpz);
            x -= v.hpz;                                  // the word's air and body, not its chest
            v.esLp += esc * (x - v.esLp);
            x = v.esLp + 0.55f * (x - v.esLp);           // its sibilance 5 dB down: a throw shimmers, never hisses
            v.send[(size_t) i] = x;
        }
        const float decay = st[0] > 0.5f ? 25.0f : jlimit (0.5f, 20.0f, st[1]);
        v.hall.setSize (jlimit (0.6f, 1.5f, st[3]));
        v.hall.setParameters (decay, jlimit (-1.0f, 1.0f, st[4]));
        v.hall.process (v.send.data(), v.outL.data(), v.outR.data(), n);
        const float lc = coef (jmin ((float) rate * 0.45f, 12000.0f)), hc = coef (120.0f);
        // Amount: on a curve (half way = a quarter of the level), so the useful settings get most of the knob
        const float amtBloom = jlimit (0.0f, 1.0f, st[5]);
        const float g = 2.2f * std::pow (amtBloom, 1.3f);   // (louder than it was: half way is clearly heard)
        if (v.eqOn) v.weq.set (v.eqSet, rate);
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { v.outL[(size_t) i], v.outR[(size_t) i] };
            for (int c = 0; c < 2; ++c)
            {
                v.lp[c] += lc * (x[c] - v.lp[c]); x[c] = v.lp[c];
                v.hp[c] += hc * (x[c] - v.hp[c]); x[c] -= v.hp[c];
                if (v.eqOn) x[c] = v.weq.process (c, x[c]);
            }
            // the throw is heard with its word, at once; it is the next words that push its tail back
            const float other = throwDuck + (1.0f - throwDuck) * fxDuck[(size_t) i];
            const float duck = other + (1.0f - other) * v.holdGain[(size_t) i];
            const float k = g * ret (i) * og * duck;
            oL[i] += x[0] * k; oR[i] += x[1] * k;
        }
    }

    // Echo: a delay in note values of the song's tempo (Sync) or in ms, in one of these characters:
    //   Tape       - each repeat darker and rounder (saturating), wow and flutter, it bends when its time moves
    //   Ping-Pong  - the repeats cross from side to side, one side bright and one dark (so on a mono track too they
    //                alternate, in colour)
    //   Wide       - far left, far right, then narrowing towards the middle
    //   Bounce     - a ball bouncing: side to side, each repeat a little sooner than the last, coming to rest
    //   Scatter    - each repeat somewhere else, never twice on the same side
    //   Centre out - the first in the middle, then opening out to the sides
    // Tone tilts every repeat darker or brighter on top. Ducked under the voice: the repeats speak in its gaps.
    const double bpm = jlimit (20.0, 400.0, blockPos.getBpm().orFallback (120.0));
    const float echoDuck = Decibels::decibelsToGain (-7.0f);
    for (auto& v : echoVoices)
    {
        if (! v.used) continue;
        auto& echo = v.echo;
        const auto& st = v.set;   // sync, time ms, note, feedback, type, tone, amount
        if (v.eqOn) v.weq.set (v.eqSet, rate);
        const int type = jlimit (0, 5, roundToInt (st[4]));
        const bool tape = type == 0;
        const int note = jlimit (0, numNotes - 1, roundToInt (st[2]));
        const double seconds = st[0] > 0.5f ? noteQuarters[note] * 60.0 / bpm : jlimit (20.0f, 2000.0f, st[1]) * 0.001;
        const float target = (float) jlimit (16.0, (double) echo.l.size() * 0.4, seconds * rate);
        if (echo.time <= 0.0f) echo.time = target;
        const float glide = tape ? 1.0f - std::exp (-1.0f / (0.25f * (float) rate)) : 1.0f - std::exp (-1.0f / (0.02f * (float) rate));
        const float fb = jlimit (0.0f, 0.95f, st[3]);
        float lpHz, hpHz; tone (st[5], lpHz, hpHz);
        if (tape) { lpHz = jmin (lpHz, 3200.0f); hpHz = jmax (hpHz, 160.0f); }
        const float lc = coef (lpHz), hc = coef (hpHz), darkC = coef (jmin (lpHz, 2200.0f));
        const float inC = coef (jmin (lpHz * 1.6f, 9000.0f));   // (the tape's record path: above its playback tone)
        const float amt = jlimit (0.0f, 1.0f, st[6]);
        const float wowInc = (float) (MathConstants<double>::twoPi * 0.5 / rate), wowDepth = (float) (0.0007 * rate);
        const float flutInc = (float) (MathConstants<double>::twoPi * 6.3 / rate), flutDepth = (float) (0.00009 * rate);
        const int size = (int) echo.l.size();
        auto wrap = [] (float& ph, float inc) { ph += inc; if (ph > MathConstants<float>::twoPi) ph -= MathConstants<float>::twoPi; };
        const float level = (tape ? 2.6f : 2.4f) * std::pow (amt, 1.3f);   // (Amount on a gentle curve: half way is clearly heard)
        for (int i = 0; i < n; ++i)
        {
            echo.time += glide * (target - echo.time);
            float d = echo.time;
            if (tape) { wrap (echo.wow, wowInc); wrap (echo.flutter, flutInc); d += wowDepth * std::sin (echo.wow) + flutDepth * std::sin (echo.flutter); }
            const float yl = echo.read (echo.l, d), yr = echo.read (echo.r, d);
            float x = v.send[(size_t) i];
            float outL = 0, outR = 0;
            if (tape)
            {
                float f[2] = { yl, yr };
                for (int c = 0; c < 2; ++c)
                {
                    echo.lp[c] += lc * (f[c] - echo.lp[c]); f[c] = echo.lp[c];
                    echo.hp[c] += hc * (f[c] - echo.hp[c]); f[c] -= echo.hp[c];
                    f[c] = std::tanh (2.2f * f[c]) / 2.2f;
                }
                // (the first repeat is coloured too; its highs rolled off before the saturation, as a tape machine's record
                // path does, so the saturation's overtones of a bright word do not fold back down as noise)
                echo.inLp[0] += inC * (x - echo.inLp[0]); echo.inLp[1] += inC * (echo.inLp[0] - echo.inLp[1]);
                x = std::tanh (1.54f * echo.inLp[1]) / 1.54f;
                echo.l[(size_t) echo.w] = x + fb * f[0]; echo.r[(size_t) echo.w] = x + fb * f[1];
                outL = f[0]; outR = f[1];
            }
            else if (type >= 2)   // the patterns: the repeats placed one by one across the stereo field
            {
                if (i == v.onsetAt) { echo.age = 0.0; echo.seed = echo.seed * 1664525u + 1013904223u; }
                const double T = jmax (16.0, (double) echo.time);
                const int k = (int) std::floor (echo.age / T);   // which repeat is sounding now (1: the first)
                float mono;
                if (type == 3)   // Bounce: a ball bouncing - each repeat a little sooner than the last, from side to side
                {
                    echo.l[(size_t) echo.w] = x;
                    mono = 0.0f; outL = outR = 0.0f;
                    double at = 0.0, step = T, gk = 1.0;
                    for (int t = 1; t <= 16; ++t)
                    {
                        at += step; step *= 0.8; if (t > 1) gk *= fb * 0.85;   // (the bounces come closer: they die a little faster)
                        if (at > (double) size - 24.0 || gk < 0.003) break;
                        const float y = echo.read (echo.l, (float) at) * (float) gk;
                        const float pan = (t & 1) ? -0.85f : 0.85f;
                        outL += y * std::sqrt (0.5f * (1.0f - pan)); outR += y * std::sqrt (0.5f * (1.0f + pan));
                    }
                    for (int c = 0; c < 2; ++c)
                    {
                        float& o = c == 0 ? outL : outR;
                        echo.lp[c] += lc * (o - echo.lp[c]); echo.hp[c] += hc * (echo.lp[c] - echo.hp[c]);
                        o = (echo.lp[c] - echo.hp[c]) * 0.7f;
                    }
                }
                else
                {
                    // one loop; where each repeat sits is chosen as it comes round
                    const float y = echo.read (echo.l, d);
                    echo.lp[0] += lc * (y - echo.lp[0]); echo.hp[0] += hc * (echo.lp[0] - echo.hp[0]);
                    mono = echo.lp[0] - echo.hp[0];
                    echo.l[(size_t) echo.w] = x + fb * mono;
                    float pan = 0.0f;
                    const int kk = jmax (1, k);
                    if (type == 2)        // Wide: far left, far right, then narrowing towards the middle
                        pan = ((kk & 1) ? -1.0f : 1.0f) * jmax (0.25f, 1.0f - 0.12f * (float) (kk - 1));
                    else if (type == 4)   // Scatter: anywhere, never twice on the same side
                    {
                        juce::uint32 h = echo.seed ^ ((juce::uint32) kk * 2654435761u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                        pan = ((kk & 1) ? -1.0f : 1.0f) * (0.3f + 0.7f * (float) (h & 0xffff) / 65535.0f);
                    }
                    else                  // Centre out: the first in the middle, then opening out to the sides
                        pan = kk == 1 ? 0.0f : ((kk & 1) ? -1.0f : 1.0f) * jmin (0.8f, 0.27f * (float) (kk - 1));
                    // (no clicks: the pan moves in about 25 ms - a repeat glides to its place, it does not jump; and before the first repeat of a new word comes round, what is
                    // still ringing from the voice's last word stays where it was)
                    if (k >= 1) echo.panNow += (1.0f - std::exp (-1.0f / (0.025f * (float) rate))) * (pan - echo.panNow);
                    outL = mono * std::sqrt (0.5f * (1.0f - echo.panNow)) * 0.7f;   // (one loop carries every repeat: a little lower than Ping-Pong's two)
                    outR = mono * std::sqrt (0.5f * (1.0f + echo.panNow)) * 0.7f;
                }
                juce::ignoreUnused (mono);
                echo.age += 1.0;
            }
            else   // Ping-Pong
            {
                // left: the tone as set; right: darker. Each repeat crosses over
                echo.lp[0] += lc * (yl - echo.lp[0]); echo.hp[0] += hc * (echo.lp[0] - echo.hp[0]);
                echo.lp[1] += darkC * (yr - echo.lp[1]); echo.hp[1] += hc * (echo.lp[1] - echo.hp[1]);
                const float fl = echo.lp[0] - echo.hp[0], fr = echo.lp[1] - echo.hp[1];
                echo.l[(size_t) echo.w] = x + fb * fr; echo.r[(size_t) echo.w] = fb * fl;
                outL = fl; outR = fr;
            }
            if (++echo.w >= size) echo.w = 0;
            if (v.eqOn) { outL = v.weq.process (0, outL); outR = v.weq.process (1, outR); }
            const float duck = echoDuck + (1.0f - echoDuck) * fxDuck[(size_t) i];
            const float k = level * ret (i) * og * duck;
            oL[i] += outL * k;
            oR[i] += outR * k;
        }
    }

}

void DualityProcessor::processStereo (AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    if (n > dryBuf.getNumSamples()) { dryBuf.setSize (2, n, false, false, true); wetBuf.setSize (2, n, false, false, true); send.resize ((size_t) n); }

    const int persp = roundToInt (pPersp->load());
    const bool wantPlate = persp <= 1;   // Object and Kensho; Subject is the words alone
    gPlate.setTargetValue (wantPlate ? 1.0f : 0.0f);
    sPre.setTargetValue (pPre->load() * 0.001f * (float) sr);
    sWidth.setTargetValue (pWidth->load()); sMix.setTargetValue (pMix->load());
    sOut.setTargetValue (Decibels::decibelsToGain (pOutput->load()));
    sLow.setTargetValue (pLow->load()); sHigh.setTargetValue (pHigh->load());

    for (int c = 0; c < 2; ++c) dryBuf.copyFrom (c, 0, buffer, c, 0, n);
    wetBuf.clear (0, n);
    const float* inL = dryBuf.getReadPointer (0); const float* inR = dryBuf.getReadPointer (1);
    float* wL = wetBuf.getWritePointer (0); float* wR = wetBuf.getWritePointer (1);

    const bool plateActive = wantPlate || gPlate.isSmoothing() || gPlate.getCurrentValue() > 1.0e-4f;
    if (plateActive)
    {
        if (! plateRunning) { plate.reset(); preDelay.reset(); for (auto* f : { &hp[0], &hp[1], &lp[0], &lp[1] }) f->reset(); plateRunning = true; }
        // the send: mono, pre-delayed, then the low and high cut
        sLow.skip (n); sHigh.skip (n);
        updateFilters (sLow.getCurrentValue(), sHigh.getCurrentValue());
        const float eAtk = 1.0f - std::exp (-1.0f / (0.0005f * (float) sr)), eRel = 1.0f - std::exp (-1.0f / (0.030f * (float) sr));
        const float dAtk = 1.0f - std::exp (-1.0f / (0.0008f * (float) sr)), dRel = 1.0f - std::exp (-1.0f / (0.060f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            preDelay.pushSample (0, 0.5f * (inL[i] + inR[i]));
            float x = preDelay.popSample (0, sPre.getNextValue());
            x = hp[1].process (hp[0].process (x));
            // the de-esser: above 4.5 kHz may not be louder than half of what is below it; an S is held down to that
            const float lo = deSplit.process (x), hi = x - lo;
            deHi += (std::abs (hi) > deHi ? eAtk : eRel) * (std::abs (hi) - deHi);
            deLo += (std::abs (lo) > deLo ? eAtk : eRel) * (std::abs (lo) - deLo);
            const float allowed = 0.5f * deLo + 1.0e-6f;
            const float target = deHi > allowed ? juce::jmax (0.25f, allowed / deHi) : 1.0f;
            deGain += (target < deGain ? dAtk : dRel) * (target - deGain);
            x = lo + hi * deGain;
            x = lp[1].process (lp[0].process (x));
            send[(size_t) i] = x;
        }
        const float rt = pDecay->load();
        plate.setParameters (rt, pDamp->load());
        // a longer plate holds more energy: part of that is taken back, so a long plate sits at about the level of a short one
        const float levelTrim = std::pow (2.2f / rt, 0.25f);
        plate.process (send.data(), wL, wR, n);
        for (int i = 0; i < n; ++i)
        {
            wL[i] = voiceLP[0].process (voiceHP[0].process (wL[i]));
            wR[i] = voiceLP[1].process (voiceHP[1].process (wR[i]));
        }

        // Duck: follows the dry voice. While it sings the plate steps back (up to 24 dB); the moment it stops,
        // the plate comes back up within a fifth of a second, so the tail blooms in the gap.
        // The voice is followed in dB, so a falling level is seen at once (a linear follower takes a second to fall 30 dB).
        const float duck = pDuck->load();
        const float atk = 1.0f - std::exp (-1.0f / (0.003f * (float) sr)), rel = 1.0f - std::exp (-1.0f / (0.040f * (float) sr));
        const float gAtk = 1.0f - std::exp (-1.0f / (0.020f * (float) sr)), gRel = 1.0f - std::exp (-1.0f / (0.080f * (float) sr));
        const int holdSamples = (int) (0.05 * sr);
        for (int i = 0; i < n; ++i)
        {
            const float lvlDb = Decibels::gainToDecibels (std::max (std::abs (inL[i]), std::abs (inR[i])), -100.0f);
            if (lvlDb > duckEnv) { duckEnv += atk * (lvlDb - duckEnv); duckHold = holdSamples; }
            else if (duckHold > 0) --duckHold;
            else duckEnv += rel * (lvlDb - duckEnv);
            float target = 1.0f;
            if (duck > 0.001f)
            {
                const float amount = jlimit (0.0f, 1.0f, (duckEnv + 50.0f) / 20.0f);   // from -50 dBFS to -30 dBFS the ducking comes in fully
                target = Decibels::decibelsToGain (-24.0f * duck * amount);
            }
            duckGain += (target < duckGain ? gAtk : gRel) * (target - duckGain);
            const float g = gPlate.getNextValue() * duckGain * 1.6f * levelTrim;   // 1.6: the EMT voicing takes ~4 dB, given back
            wL[i] *= g; wR[i] *= g;
        }
    }
    else
    {
        if (plateRunning) { plate.reset(); plateRunning = false; }
        gPlate.skip (n); sPre.skip (n); sLow.skip (n); sHigh.skip (n);
    }

    float* oL = buffer.getWritePointer (0); float* oR = buffer.getWritePointer (1);
    double sumL = 0, sumR = 0, inSumL = 0, inSumR = 0;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float wl = wL[i], wr = wR[i];
        const float w = sWidth.getNextValue();   // the width of the plate (mid / side)
        const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * w;
        wl = m + s; wr = m - s;
        // Mix: the balance of plate to voice is mix : (1 - mix) as before, but the louder of the two stays at full level,
        // so the voice keeps its level up to the middle (Duality is an insert on the vocal, or an ARA extension on it)
        const float mix = sMix.getNextValue(), og = sOut.getNextValue();
        const float dryG = mix <= 0.5f ? 1.0f : (1.0f - mix) / mix, wetG = mix <= 0.5f ? mix / (1.0f - mix) : 1.0f;
        oL[i] = (inL[i] * dryG + wl * wetG) * og;
        oR[i] = (inR[i] * dryG + wr * wetG) * og;
        sumL += oL[i] * oL[i]; sumR += oR[i] * oR[i];
        inSumL += inL[i] * inL[i]; inSumR += inR[i] * inR[i];
        peak = std::max ({ peak, std::abs (oL[i]), std::abs (oR[i]) });
    }
    meterOut[0] = (float) (sumL / n); meterOut[1] = (float) (sumR / n);
    meterIn[0] = (float) (inSumL / n); meterIn[1] = (float) (inSumR / n);
    peakOut = peak;
}

//==============================================================================
int DualityProcessor::getNumPrograms() { return (int) programs().size(); }
const String DualityProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (programs()[(size_t) i].name) : String(); }

void DualityProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (param))
            if (rp->getParameterID() != "mix" && rp->getParameterID() != "output")   // a preset keeps your mix and level
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, value] : programs()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void DualityProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DualityProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = ValueTree::fromXml (*xml);
    currentProgram = jlimit (0, getNumPrograms() - 1, (int) state.getProperty ("program", 0));
    apvts.replaceState (state);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

AudioProcessorEditor* DualityProcessor::createEditor() { return new ArtifactsEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DualityProcessor(); }

#if JucePlugin_Enable_ARA
bool DualityProcessor::pickRegion (ARAPlaybackRegion*& region, DualityARA::DocumentController*& doc)
{
    if (! isBoundToARA()) return false;
    // Cubase shows the editor in an instance of its own, which plays nothing: the event comes from what is selected,
    // else what this instance plays, else the track shown last, else the document's first track
    region = nullptr; doc = nullptr;
    ARA::PlugIn::DocumentController* araDC = nullptr;
    if (auto* ev = getEditorView())
    {
        araDC = ev->getDocumentController();
        const auto sel = ev->getViewSelection().getEffectivePlaybackRegions<ARAPlaybackRegion>();
        if (! sel.empty()) region = sel.front();
    }
    if (auto* renderer = getPlaybackRenderer<DualityARA::PlaybackRenderer>())
    {
        if (araDC == nullptr) araDC = renderer->getDocumentController();
        if (region == nullptr && ! renderer->getPlaybackRegions().empty()) region = renderer->getPlaybackRegions().front();
    }
    if (auto* r = getEditorRenderer())
        if (araDC == nullptr) araDC = r->getDocumentController();
    doc = araDC != nullptr ? ARADocumentControllerSpecialisation::getSpecialisedDocumentController<DualityARA::DocumentController> (araDC) : nullptr;
    if (doc == nullptr) return false;
    if (region == nullptr)
    {
        ARARegionSequence* pick = nullptr;
        for (auto* seq : doc->getDocument()->getRegionSequences())
            if (! seq->getPlaybackRegions().empty() && (pick == nullptr || seq == editTrack)) pick = seq;
        if (pick != nullptr) region = pick->getPlaybackRegions().front();
    }
    return region != nullptr;
}
#endif

//==============================================================================
// The Words window's view of the vocal event (ARA): its names, its waveform (read once, in the background), where the song is.
WordsView DualityProcessor::getWordsView()
{
    WordsView v;
   #if JucePlugin_Enable_ARA
    if (! isBoundToARA()) return v;
    v.ara = true;
    ARAPlaybackRegion* region = nullptr;
    DualityARA::DocumentController* doc = nullptr;
    if (! pickRegion (region, doc)) return v;
   #if DUALITY_WORDS
    // the safety net caught something: noted in the words log (when and with which build), to find what broke
    if (const int caught = doc->safetyResets.load(); caught != doc->safetyLogged)
    {
        doc->safetyLogged = caught;
        DualityWords::modelFile().getSiblingFile ("Duality words log.txt")
            .appendText ("---- " + Time::getCurrentTime().toString (true, true) + "  build " ARTIFACTS_BUILD "\nSAFETY: a broken block was silenced and the effects reset ("
                         + String (caught) + " so far)\n");
    }
   #endif

    // the knobs and the document agree: the track's settings on a new track, then whichever side moved
    {
        auto* seq = region->getRegionSequence();
        float now[DualityParams::numShared]; for (int i = 0; i < DualityParams::numShared; ++i) now[i] = own[(size_t) i]->load();
        if (auto* st = doc->settingsFor (seq, seq, now, true))
        {
            float sh[DualityParams::numShared]; st->get (sh);
            auto push = [this] (int i, float x)
            {
                if (auto* p = apvts.getParameter (DualityARA::sharedIDs[i])) p->setValueNotifyingHost (p->convertTo0to1 (x));
                mirror[(size_t) i] = x;   // (a value the knob rounds comes back next time, and is then the track's)
            };
            if (seq != editTrack)
            {
                editTrack = seq;
                for (int i = 0; i < DualityParams::numShared; ++i) push (i, sh[i]);
                st->get (mirror.data());
            }
            else
                for (int i = 0; i < DualityParams::numShared; ++i)
                {
                    if (now[i] != mirror[(size_t) i]) { st->v[(size_t) i].store (now[i]); mirror[(size_t) i] = now[i]; }
                    else if (sh[i] != mirror[(size_t) i]) push (i, sh[i]);
                }
        }
    }
    auto* modification = region->getAudioModification();
    auto* source = modification->getAudioSource();
    auto text = [] (const char* s) { return s != nullptr ? String::fromUTF8 (s) : String(); };
    if (auto* seq = region->getRegionSequence()) v.track = text (seq->getName());
    v.clip = text (region->getEffectiveName());
    if (v.clip.isEmpty()) v.clip = text (source->getName());
    const double startInSource = region->getStartInAudioModificationTime(), length = region->getDurationInAudioModificationTime();
    v.length = length;
    const double t = doc->songTime.load();
    if (t >= 0.0)
    {
        const double rel = t - region->getStartInPlaybackTime();
        v.playhead = rel >= 0.0 && rel <= region->getDurationInPlaybackTime() ? rel : -1.0;
    }
    v.playing = doc->playing.load();

   #if DUALITY_WORDS
    // the words: this event's part of its recording's words, in the event's time; heard the first time it is shown
    {
        auto words = doc->wordsOf (source);
        using H = DualityARA::DocumentController::Hearing;
        if (words.state == H::none) { doc->hear (source, false); words = doc->wordsOf (source); }
        const double end = startInSource + length;
        for (int i = 0; i < (int) words.words.size(); ++i)
        {
            const auto& w = words.words[(size_t) i];
            if (w.t1 <= startInSource || w.t0 >= end) continue;
            WordsView::Word x; x.text = w.text; x.t0 = w.t0 - startInSource; x.t1 = w.t1 - startInSource;
            x.confidence = w.confidence; x.selected = w.selected; x.id = i; x.effects = w.effects; x.echoSet = w.echo; x.throwSet = w.thr; x.doubleSet = w.dbl; x.eqSet = w.eq;
            v.words.push_back (x);
        }
        {   // the effects' times, for their tails in the window
            using namespace DualityParams;
            auto own1 = [this] (Index i) { return own[(size_t) i]->load(); };
            const int note = jlimit (0, numNotes - 1, roundToInt (own1 (enote)));
            v.echoSeconds = own1 (esync) > 0.5f ? noteQuarters[note] * 60.0 / jlimit (20.0, 400.0, doc->bpm.load()) : own1 (etime) * 0.001;
            v.throwSeconds = own1 (tfreeze) > 0.5f ? 12.0 : own1 (tdecay);
            v.bpm = doc->bpm.load();
        }
        auto pc = [] (float p) { return String (roundToInt (jlimit (0.0f, 1.0f, p) * 100.0f)) + "%"; };
        switch (words.state)
        {
            case H::none:     v.status = "WAITING FOR THE HOST TO SHARE THE AUDIO"; break;
            case H::waiting:  v.status = "ABOUT TO LISTEN"; v.progress = 0.0f; break;
            case H::reading:  v.status = "READING THE VOCAL " + pc (words.progress); v.progress = 0.0f; break;
            case H::fetching: v.status = "FETCHING THE LISTENING MODEL " + pc (words.progress) + " (ONCE)"; v.progress = words.progress; break;
            case H::hearing:  v.status = "HEARING THE WORDS " + pc (words.progress); v.progress = words.progress; break;
            case H::failed:   v.status = words.error + String::fromUTF8 ("  \xc2\xb7  PRESS TRANSCRIBE TO TRY AGAIN"); break;
            case H::done:     v.status = v.words.empty() ? String ("NO WORDS HEARD") : String ((int) v.words.size()) + " WORDS" + (words.note.isNotEmpty() ? String::fromUTF8 (" \xc2\xb7 ") + words.note : String()); break;
        }
    }
   #endif

    // the waveform: one peak per 10 ms of the event's own audio, read once per event (and again if it is trimmed)
    const auto key = String::toHexString ((pointer_sized_int) source) + ":" + String (startInSource, 3) + ":" + String (length, 3);
    {
        std::lock_guard<std::mutex> g (peakMutex);
        if (key == peakKey) { v.peaks = peaks; return v; }
        peakKey = key; peaks.clear();
    }
    if (! source->isSampleAccessEnabled()) { std::lock_guard<std::mutex> g (peakMutex); peakKey.clear(); return v; }
    auto reader = std::make_shared<std::unique_ptr<ARAAudioSourceReader>> (std::make_unique<ARAAudioSourceReader> (source));
    const double sr = source->getSampleRate();
    const int64 first = (int64) std::llround (startInSource * sr), total = (int64) std::llround (length * sr);
    peakPool.addJob ([this, reader, key, sr, first, total]
    {
        std::vector<float> out;
        const int per = jmax (1, (int) std::lround (sr * 0.01)), chunk = per * 100;
        AudioBuffer<float> buf (2, chunk);
        for (int64 pos = 0; pos < total; pos += chunk)
        {
            const int count = (int) jmin ((int64) chunk, total - pos);
            if (! (*reader)->read (&buf, 0, count, first + pos, true, true)) break;
            for (int i = 0; i < count; i += per)
            {
                float m = 0.0f;
                for (int j = i; j < jmin (count, i + per); ++j) m = jmax (m, std::abs (buf.getSample (0, j)), std::abs (buf.getSample (1, j)));
                out.push_back (jmin (1.0f, m));
            }
            std::lock_guard<std::mutex> g (peakMutex);
            if (peakKey != key) break;   // another event in the meantime
        }
        {
            std::lock_guard<std::mutex> g (peakMutex);
            if (peakKey == key) peaks = std::move (out);
        }
        MessageManager::callAsync ([reader] { reader->reset(); });   // the reader is let go on the message thread, where it was made
    });
   #endif
    return v;
}

void DualityProcessor::wordsAction (const WordsAction& a)
{
   #if JucePlugin_Enable_ARA && DUALITY_WORDS
    ARAPlaybackRegion* region = nullptr;
    DualityARA::DocumentController* doc = nullptr;
    if (! pickRegion (region, doc)) return;
    auto* source = region->getAudioModification()->getAudioSource();
    const double from = region->getStartInAudioModificationTime(), to = from + region->getDurationInAudioModificationTime();
    switch (a.kind)
    {
        case WordsAction::select:     doc->selectWords (source, a.first, a.last, from, to); break;
        case WordsAction::edit:       doc->editWord (source, a.first, a.text); break;
        case WordsAction::remove:     doc->removeWords (source, a.first, a.last); break;
        case WordsAction::transcribe: doc->hear (source, true); break;
        case WordsAction::effect:     doc->setEffect (source, a.first, a.last != 0, from, to, a.values); break;
        case WordsAction::settings:   doc->setWordSettings (source, a.first, from, to, a.values); break;
        case WordsAction::paste:      doc->pasteEffects (source, from, to, a.values); break;
        case WordsAction::selectLike: doc->selectLike (source, a.first, from, to); break;
        case WordsAction::retime:
            if (a.values.size() >= 2) doc->retimeWord (source, a.first, from + a.values[0], from + a.values[1]);
            break;
        case WordsAction::lyrics:     doc->placeLyrics (source, a.text); break;
        case WordsAction::locate:
            if (auto* pc = doc->getDocumentController()->getHostPlaybackController())
                pc->requestSetPlaybackPosition (region->getStartInPlaybackTime() + a.time);
            break;
    }
   #else
    ignoreUnused (a);
   #endif
}
