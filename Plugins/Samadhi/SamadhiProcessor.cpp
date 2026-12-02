#include "SamadhiProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout SamadhiProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    auto dial = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1); });
    auto choice = [&] (const char* id, const char* name, StringArray items, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    const auto e = effortCurve (0.5f);   // (the defaults: right effort)

    // the fast stage (FET)
    choice ("consoleon", "Fast In", { "Out", "In" }, 1);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "cdrive", 1 }, "Fast Input", NormalisableRange<float> (0.0f, 10.0f, 0.01f), e.input, dial));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "wow", 1 }, "Fast Output", NormalisableRange<float> (-10.0f, 10.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "hum", 1 }, "Fast Attack", NormalisableRange<float> (1.0f, 7.0f, 0.01f), e.attack, dial));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "glue", 1 }, "Fast Release", NormalisableRange<float> (1.0f, 7.0f, 0.01f), e.release, dial));
    choice ("xfmr", "Fast Ratio", { "4", "8", "12", "20", "All" }, (int) e.ratio);
    // the hero: the whole chain at once
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "drift", 1 }, "Effort", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, pct));
    choice ("tapeon", "Auto Gain", { "Off", "On" }, 1);
    // the slow stage (opto)
    choice ("valveon", "Slow In", { "Out", "In" }, 1);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "vdrive", 1 }, "Peak Reduction", NormalisableRange<float> (0.0f, 100.0f, 0.1f), e.peakReduction, dial));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sag", 1 }, "Slow Gain", NormalisableRange<float> (-10.0f, 10.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    choice ("vtype", "Mode", { "Compress", "Limit" }, 0);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "bias", 1 }, "Emphasis", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f, pct));
    // output
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tsat", 1 }, "Saturation", NormalisableRange<float> (0.0f, 1.0f, 0.001f), e.warmth, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Sidechain Low Cut", NormalisableRange<float> (20.0f, 300.0f, 1.0f, 0.5f), e.sidechain,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 21.0f ? String ("Off") : String (roundToInt (v)) + " Hz"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    choice ("meter", "Meter", { "Fast", "Slow", "Out" }, 2);
    return { p.begin(), p.end() };
}

// Effort's journey (0..1; right effort at 0.5, 12 o'clock): from untouched, through gentle levelling and the warm
// finished vocal, to dense and close; past about 0.7 (2 o'clock) it works hard and colours more - overcooking.
// Voiced on a male vocal: the sidechain low cut sits around 100-140 Hz, below the chest but above the rumble.
SamadhiProcessor::EffortSettings SamadhiProcessor::effortCurve (float e)
{
    e = jlimit (0.0f, 1.0f, e);
    EffortSettings s;
    s.input = 1.0f + 6.0f * std::pow (e, 0.9f) + (e > 0.7f ? 6.0f * (e - 0.7f) : 0.0f);   // how hard the FET is driven
    s.attack = 2.0f + 3.0f * e;                                  // slow (lets the consonants through) .. quicker
    s.release = 2.5f + 3.0f * e;                                 // long .. quicker
    s.ratio = e < 0.82f ? 0.0f : 1.0f;                           // 4:1, then 8:1 as it overcooks
    s.peakReduction = 8.0f + 52.0f * e + (e > 0.7f ? 40.0f * (e - 0.7f) : 0.0f);
    s.warmth = 0.08f + 0.5f * e + (e > 0.7f ? 0.9f * (e - 0.7f) : 0.0f);
    s.sidechain = 100.0f + 40.0f * e;
    return s;
}

SamadhiProcessor::SamadhiProcessor()
    : ArtifactsProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", AudioChannelSet::stereo(), true),
                          createLayout(), "Samadhi")
{
    apvts.addParameterListener ("drift", this);
}

SamadhiProcessor::~SamadhiProcessor() { cancelPendingUpdate(); apvts.removeParameterListener ("drift", this); }

// Effort turned: the knobs it sets follow (on the message thread, as the person would turn them). Not while a project
// is loading - then every knob comes back as it was saved, the fine-tuning included.
void SamadhiProcessor::parameterChanged (const String&, float value)
{
    if (Time::getMillisecondCounterHiRes() < settlingUntil.load()) return;
    pendingEffort.store (value);
    if (MessageManager::existsAndIsCurrentThread()) { cancelPendingUpdate(); applyEffort (value); }   // (turned on the panel)
    else triggerAsyncUpdate();                                                                        // (automation, from the audio thread)
}

void SamadhiProcessor::applyEffort (float e)
{
    const auto s = effortCurve (e);
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
        {
            const float n = p->convertTo0to1 (v);
            if (std::abs (n - p->getValue()) > 1.0e-4f) p->setValueNotifyingHost (n);
        }
    };
    turning = true;
    set ("cdrive", s.input); set ("hum", s.attack); set ("glue", s.release); set ("xfmr", s.ratio);
    set ("vdrive", s.peakReduction); set ("tsat", s.warmth); set ("tone", s.sidechain);
    turning = false;
}

bool SamadhiProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    return out == AudioChannelSet::stereo() && (in == AudioChannelSet::stereo() || in == AudioChannelSet::mono());
}

void SamadhiProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    fastEnv = optFast = optSlow = optMemory = optLight = 0.0f;
    for (auto& a : scHpZ) a[0] = a[1] = 0;
    lastScHz = -1.0f; empLp = 0.0f;
    for (int c = 0; c < 2; ++c) { bodyLp[c] = topLp[c] = dcBlock[c] = dcPrev[c] = 0.0f; kHp[c][0] = kHp[c][1] = kShelf[c][0] = kShelf[c][1] = 0.0f; }
    loudIn = loudOut = 0.0f; autoGain = 1.0f; shortMs = 0.0f; refMs = 0.004f;   // (-24 dB until the voice is heard)
    auto dB = [this] (const char* id) { return Decibels::decibelsToGain (apvts.getRawParameterValue (id)->load()); };
    sOut.reset (sampleRate, 0.03); sOut.setCurrentAndTargetValue (dB ("output"));
    sFastOut.reset (sampleRate, 0.03); sFastOut.setCurrentAndTargetValue (dB ("wow"));
    sSlowGain.reset (sampleRate, 0.03); sSlowGain.setCurrentAndTargetValue (dB ("sag"));
    sMix.reset (sampleRate, 0.03); sMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
}

void SamadhiProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals nd;
    bypassedNow.store (false);
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const bool fIn = P ("consoleon") > 0.5f, oIn = P ("valveon") > 0.5f, autoOn = P ("tapeon") > 0.5f;
    fastOn.store (fIn); slowOn.store (oIn);
    const double rate = sr;
    auto coef = [rate] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (jmax (1.0e-6, seconds) * rate))); };

    // ---- the fast stage (FET): threshold from Input (more Input, more of the voice is over it)
    const float input = P ("cdrive");
    const float ref = Decibels::gainToDecibels (std::sqrt (refMs) + 1.0e-9f);       // how loud this voice is recorded
    const float fThresh = ref + 25.0f - 3.2f * input;                                // (so the sweet spot is the same, hot or quiet)
    const float atkKnob = P ("hum"), relKnob = P ("glue");
    const float fAtk = 0.0008f * std::pow (0.025f, (atkKnob - 1.0f) / 6.0f);         // 0.8 ms .. 20 us (7: fastest)
    const float fRel = 1.1f * std::pow (0.05f / 1.1f, (relKnob - 1.0f) / 6.0f);      // 1.1 s .. 50 ms
    const int ratioIx = jlimit (0, 4, roundToInt (P ("xfmr")));
    const float fRatio = std::array<float, 5> { 4.0f, 8.0f, 12.0f, 20.0f, 30.0f }[(size_t) ratioIx];
    const bool allButtons = ratioIx == 4;
    const float fKnee = allButtons ? 1.0f : 5.0f;
    const float fAtkC = coef (fAtk * (allButtons ? 0.6f : 1.0f)), fRelC = coef (fRel);
    // ---- the slow stage (opto): Peak Reduction sets how much the cell sees
    const float pr = P ("vdrive");
    const float oThresh = ref + 12.0f - 0.4f * pr;
    const bool limit = P ("vtype") > 0.5f;
    const float oRatio = limit ? 10.0f : 3.0f, oKnee = limit ? 4.0f : 10.0f;
    const float emph = P ("bias");
    const float oAtkC = coef (0.010), oRelFastC = coef (0.06), lightC = coef (0.002);
    // ---- the sidechain low cut (both stages), a 2-pole high-pass
    const float scHz = P ("tone");
    if (std::abs (scHz - lastScHz) > 0.5f)
    {
        lastScHz = scHz;
        const double w = MathConstants<double>::twoPi * jmax (10.0f, scHz) / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.707);
        const double a0 = 1 + al;
        scHpB0 = (1 + cw) / 2 / a0; scHpB1 = -(1 + cw) / a0; scHpB2 = (1 + cw) / 2 / a0; scHpA1 = -2 * cw / a0; scHpA2 = (1 - al) / a0;
    }
    const bool scOn = scHz >= 21.0f;
    const float empC = coef (1.0 / (MathConstants<double>::twoPi * 2000.0));
    // ---- warmth
    const float warmth = P ("tsat");
    // into the valve: the voice's own level first brought to a working level (-18 dB), so the colour at a setting is the
    // same whether the take was recorded hot or quiet; then Saturation drives it
    const float drive = jmin (5.0f, 0.3f + 8.0f * warmth * warmth) * Decibels::decibelsToGain (jlimit (-12.0f, 18.0f, -18.0f - ref));
    const float bias = 0.22f;                                     // a triode's lean: mostly 2nd harmonic
    const float bodyGain = Decibels::decibelsToGain (1.6f * warmth) - 1.0f;   // the transformer's low-end weight (up to +1.6 dB)
    const float bodyC = coef (1.0 / (MathConstants<double>::twoPi * 140.0));
    const float topC = coef (1.0 / (MathConstants<double>::twoPi * (22000.0 - 7000.0 * warmth)));   // the very top softened as it is driven
    const float dcC = coef (1.0 / (MathConstants<double>::twoPi * 8.0));
    // ---- auto gain: K-weighted loudness in and out over ~3 s; the correction follows slowly (never pumps)
    const float loudC = coef (3.0), agC = coef (1.5), refC = coef (8.0), shortC = coef (0.05);
    const float khC = coef (1.0 / (MathConstants<double>::twoPi * 60.0)), ksC = coef (1.0 / (MathConstants<double>::twoPi * 1500.0));

    sOut.setTargetValue (Decibels::decibelsToGain (P ("output")));
    sFastOut.setTargetValue (Decibels::decibelsToGain (P ("wow")));
    sSlowGain.setTargetValue (Decibels::decibelsToGain (P ("sag")));
    sMix.setTargetValue (P ("mix"));

    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);
    float mIn[2] {}, mOut[2] {}, peak = 0.0f, grF = 0.0f, grO = 0.0f;
    auto kweight = [&] (int c, float x)
    {
        kHp[c][0] += khC * (x - kHp[c][0]); const float hp = x - kHp[c][0];
        kShelf[c][0] += ksC * (hp - kShelf[c][0]); return hp + 0.58f * (hp - kShelf[c][0]);   // (+4 dB above ~1.5 kHz)
    };
    for (int i = 0; i < n; ++i)
    {
        const float dryL = L[i], dryR = R[i];
        float x[2] = { dryL, dryR };
        mIn[0] += dryL * dryL; mIn[1] += dryR * dryR;
        {
            const float a = kweight (0, dryL), b = kweight (1, dryR), e2 = 0.5f * (a * a + b * b);
            loudIn += loudC * (e2 - loudIn);
            // the voice's own level, learned over seconds while it sings (pauses and breaths do not count)
            shortMs += shortC * (e2 - shortMs);
            if (shortMs > 3.0e-6f && shortMs > refMs * 0.05f) refMs += refC * (shortMs - refMs);
        }

        // the fast stage
        if (fIn)
        {
            float sc = std::max (std::abs (x[0]), std::abs (x[1]));
            if (scOn)
            {
                const double m = 0.5 * (x[0] + x[1]);
                const double y = scHpB0 * m + scHpZ[0][0];
                scHpZ[0][0] = scHpB1 * m - scHpA1 * y + scHpZ[0][1];
                scHpZ[0][1] = scHpB2 * m - scHpA2 * y;
                sc = std::max (std::abs ((float) y) * 1.41f, 0.25f * sc);   // (mostly the filtered voice; a little of the rest)
            }
            const float lv = Decibels::gainToDecibels (sc + 1.0e-9f);
            const float over = lv - fThresh;
            float target = 0.0f;   // dB of reduction, soft knee
            if (over > fKnee * 0.5f) target = over * (1.0f - 1.0f / fRatio);
            else if (over > -fKnee * 0.5f) { const float t = over + fKnee * 0.5f; target = (1.0f - 1.0f / fRatio) * t * t / (2.0f * fKnee); }
            fastEnv += (target > fastEnv ? fAtkC : fRelC) * (target - fastEnv);
            // the FET's own grain under heavy reduction (all buttons in most of all)
            const float g = Decibels::decibelsToGain (-fastEnv) * sFastOut.getNextValue();
            const float grit = allButtons ? 0.15f : 0.03f * jmin (1.0f, fastEnv / 12.0f);
            for (auto& v : x) { v *= g; v = v + grit * (v * std::abs (v) - v * v * v * 0.3f); }
            grF = std::max (grF, fastEnv);
        }
        else sFastOut.skip (1);

        // warmth: valve, then the transformer (a little more body, the very top softened); level-matched when quiet
        if (warmth > 0.001f)
            for (int c = 0; c < 2; ++c)
            {
                float v = analog::warmTriode (x[c] * drive, bias) / drive;
                dcBlock[c] += dcC * (v - dcBlock[c]); v -= dcBlock[c];   // (the valve's lean leaves a little DC)
                bodyLp[c] += bodyC * (v - bodyLp[c]); v += bodyGain * bodyLp[c];
                topLp[c] += topC * (v - topLp[c]); v = topLp[c];
                x[c] = v;
            }

        // the slow stage (opto)
        if (oIn)
        {
            double m = 0.5 * ((double) x[0] + x[1]);
            if (scOn)
            {
                const double y = scHpB0 * m + scHpZ[1][0];
                scHpZ[1][0] = scHpB1 * m - scHpA1 * y + scHpZ[1][1];
                scHpZ[1][1] = scHpB2 * m - scHpA2 * y;
                m = y;
            }
            empLp += empC * ((float) m - empLp);
            const float scv = (float) m + emph * 3.0f * ((float) m - empLp);   // Emphasis: the highs heard louder
            optLight += lightC * (std::abs (scv) * 1.41f - optLight);           // the panel's light
            const float over = Decibels::gainToDecibels (optLight + 1.0e-9f) - oThresh;
            float target = 0.0f;
            if (over > oKnee * 0.5f) target = over * (1.0f - 1.0f / oRatio);
            else if (over > -oKnee * 0.5f) { const float t = over + oKnee * 0.5f; target = (1.0f - 1.0f / oRatio) * t * t / (2.0f * oKnee); }
            const float now = optFast + optSlow;
            if (target > now) { const float d = oAtkC * (target - now); optFast += 0.5f * d; optSlow += 0.5f * d; }
            else
            {
                // letting go: half quickly (60 ms), the rest slowly - 0.5 s, up to 5 s after long, deep work
                optFast += oRelFastC * (0.0f - optFast);
                const float slowT = 0.5f + 4.5f * optMemory;
                optSlow += coef (slowT) * (0.0f - optSlow);
            }
            optMemory += (now > 1.0f ? coef (8.0) * (jmin (1.0f, now / 10.0f) - optMemory) : coef (20.0) * (0.0f - optMemory));
            const float g = Decibels::decibelsToGain (-(optFast + optSlow)) * sSlowGain.getNextValue();
            x[0] *= g; x[1] *= g;
            grO = std::max (grO, optFast + optSlow);
        }
        else sSlowGain.skip (1);

        // auto gain: as loud out as in (by loudness, over seconds), quiet passages left alone
        { const float a = kweight (0, x[0]), b = kweight (1, x[1]); loudOut += loudC * (0.5f * (a * a + b * b) - loudOut); }
        if (autoOn && loudIn > 1.0e-6f && loudOut > 1.0e-9f)   // (above about -60 dB)
        {
            const float want = jlimit (0.25f, 4.0f, std::sqrt (loudIn / loudOut));
            autoGain += agC * (want - autoGain);
        }
        else if (! autoOn) autoGain += agC * (1.0f - autoGain);
        // (the stages' own Output and Gain are the person's: taken back out of what auto gain hears)
        const float user = (fIn ? sFastOut.getCurrentValue() : 1.0f) * (oIn ? sSlowGain.getCurrentValue() : 1.0f);
        const float ag = autoOn ? autoGain * user : 1.0f;

        const float mix = sMix.getNextValue(), og = sOut.getNextValue();
        const float l = (dryL + mix * (x[0] * ag - dryL)) * og, r = (dryR + mix * (x[1] * ag - dryR)) * og;
        L[i] = l; R[i] = r;
        mOut[0] += l * l; mOut[1] += r * r;
        peak = std::max ({ peak, std::abs (l), std::abs (r) });
    }
    // (loudOut is measured before auto gain and the person's own make-up: what auto gain compensates is the chain)
    for (int c = 0; c < 2; ++c) { meterIn[c].store (mIn[c] / (float) jmax (1, n)); meterOut[c].store (mOut[c] / (float) jmax (1, n)); }
    peakOut.store (peak);
    grFast.store (grF); grSlow.store (grO); grDb.store (grF + grO);
}

void SamadhiProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void SamadhiProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    settlingUntil.store (Time::getMillisecondCounterHiRes() + 500.0);   // (the saved knobs stay as they were)
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml != nullptr && xml->hasTagName (apvts.state.getType())) apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* SamadhiProcessor::createEditor() { return new ArtifactsEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SamadhiProcessor(); }
