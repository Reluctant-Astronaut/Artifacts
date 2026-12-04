#include "MettaProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout MettaProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
    auto choice = [&] (const char* id, const char* name, StringArray items, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto flt = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, AudioParameterFloatAttributes a)
    { p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, a)); };
    const auto l = loveCurve (0.5f, 0);

    choice ("consoleon", "Smoothing In", { "Out", "In" }, 1);
    // the focus: where it works, marked on the chart with the mouse (100 Hz .. 16 kHz)
    flt ("cdrive", "Focus Low", NormalisableRange<float> (100.0f, 16000.0f, 1.0f, 0.25f), 200.0f, hz);
    flt ("hum", "Focus High", NormalisableRange<float> (100.0f, 16000.0f, 1.0f, 0.25f), 15000.0f, hz);
    flt ("glue", "Sharpness", NormalisableRange<float> (0.0f, 1.0f, 0.001f), l.sharpness, pct);
    flt ("wow", "Speed", NormalisableRange<float> (0.0f, 1.0f, 0.001f), l.speed, pct);
    flt ("drift", "Love", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
         AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)); }));
    choice ("valveon", "De-ess In", { "Out", "In" }, 1);
    flt ("vdrive", "De-ess", NormalisableRange<float> (0.0f, 1.0f, 0.001f), l.deess, pct);
    flt ("sag", "S Frequency", NormalisableRange<float> (3000.0f, 12000.0f, 1.0f, 0.5f), 6000.0f, hz);   // (where the test vocal's S's sit; Learn finds any voice's)
    flt ("bias", "De-ess Range", NormalisableRange<float> (0.0f, 12.0f, 0.1f), 6.0f,
         AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; }));
    choice ("vtype", "Source", { "Voice", "Guitar", "Strings", "Reed", "Bus" }, 0);
    choice ("tapeon", "Learn", { "Off", "On" }, 0);
    choice ("noiseon", "Delta", { "Off", "On" }, 0);
    flt ("mix", "Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, pct);
    flt ("output", "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
         AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; }));
    return { p.begin(), p.end() };
}

// Love's journey: as it rises it listens more broadly (Sharpness down), reacts a little quicker, and the de-esser
// does more. Each source starts from its own place: strings and reeds ring at narrow pitches, a guitar's body is broad.
MettaProcessor::LoveSettings MettaProcessor::loveCurve (float love, int source)
{
    love = jlimit (0.0f, 1.0f, love);
    // (Bus: a whole mix - broad and slow, and the de-esser left to you)
    const float sharpBase[] = { 0.70f, 0.60f, 0.80f, 0.75f, 0.40f }, deessBase[] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    const float deessSlope[] = { 0.26f, 0.13f, 0.13f, 0.13f, 0.0f };
    const int s = jlimit (0, 4, source);
    const float speed = s == 4 ? 0.2f + 0.2f * love : 0.35f + 0.35f * love;
    return { jlimit (0.0f, 1.0f, sharpBase[s] - (s == 4 ? 0.2f : 0.35f) * love), speed, jlimit (0.0f, 1.0f, deessBase[s] + deessSlope[s] * love) };
}

MettaProcessor::MettaProcessor()
    : ArtifactsProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", AudioChannelSet::stereo(), true),
                          createLayout(), "Metta")
{
    apvts.addParameterListener ("drift", this);
    apvts.addParameterListener ("vtype", this);
}

MettaProcessor::~MettaProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener ("drift", this);
    apvts.removeParameterListener ("vtype", this);
}

// Love (or Source) turned: Sharpness, Speed and De-ess follow, on the message thread. Not while a project loads.
void MettaProcessor::parameterChanged (const String&, float)
{
    if (Time::getMillisecondCounterHiRes() < settlingUntil.load()) return;
    loveDirty.store (true);
    if (MessageManager::existsAndIsCurrentThread()) { cancelPendingUpdate(); handleAsyncUpdate(); }
    else triggerAsyncUpdate();
}

void MettaProcessor::handleAsyncUpdate()
{
    if (const float ess = pendingEss.exchange (0.0f); ess > 0.0f)   // (Learn found the voice's S's)
        if (auto* p = apvts.getParameter ("sag")) p->setValueNotifyingHost (p->convertTo0to1 (ess));
    if (! loveDirty.exchange (false)) return;
    const auto l = loveCurve (apvts.getRawParameterValue ("drift")->load(), roundToInt (apvts.getRawParameterValue ("vtype")->load()));
    for (auto [id, v] : { std::pair { "glue", l.sharpness }, std::pair { "wow", l.speed }, std::pair { "vdrive", l.deess } })
        if (auto* p = apvts.getParameter (id))
            if (const float n = p->convertTo0to1 (v); std::abs (n - p->getValue()) > 1.0e-4f) p->setValueNotifyingHost (n);
}

bool MettaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    return out == AudioChannelSet::stereo() && (in == AudioChannelSet::stereo() || in == AudioChannelSet::mono());
}

void MettaProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    const int scale = sr > 100000.0 ? 4 : sr > 50000.0 ? 2 : 1;   // (the same band width in Hz at any rate)
    order = 10 + (scale == 4 ? 2 : scale == 2 ? 1 : 0);
    N = 1 << order; hop = N / 4; K = N / 2 + 1; cnt = 0;
    fft = std::make_unique<dsp::FFT> (order);
    win.resize ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) N));
    for (int c = 0; c < 2; ++c)
    {
        inBuf[(size_t) c].assign ((size_t) N, 0.0f); outAcc[(size_t) c].assign ((size_t) N, 0.0f);
        delay[(size_t) c].assign ((size_t) N, 0.0f);
        spec[c].assign ((size_t) (2 * N), 0.0f);
    }
    delayPos = 0;
    for (auto* v : { &det, &env, &shapeDb, &cutDb, &cutSm, &gain, &binHz }) v->assign ((size_t) K, 0.0f);
    std::fill (det.begin(), det.end(), -120.0f);
    prefix.assign ((size_t) K + 1, 0.0f);
    bandOf.assign ((size_t) K, 0.0f);
    for (int k = 0; k < K; ++k)
    {
        binHz[(size_t) k] = (float) k * (float) sr / (float) N;
        bandOf[(size_t) k] = jlimit (0.0f, (float) learnBands - 1.001f, (float) learnBands * std::log (jmax (20.0f, binHz[(size_t) k]) / 20.0f) / std::log (1000.0f));
    }
    viewIn.assign (viewPoints, -120.0f);
    deessNow = smoothNow = heardNow = 0.0f; wasLearning = false;
    for (auto* b : { &dsHp, &dsLp, &bodyHp, &bodyLp, &split[0], &split[1] }) b->reset();
    bodyHp.set (true, 250.0, sr); bodyLp.set (false, 3000.0, sr);
    eSib = eBody = dsGain = 0.0f; lastEssHz = -1.0f;
    gRing.assign ((size_t) N, 0.0f); gPos = 0;
    essAcc.assign ((size_t) K, 0.0); essFrames = 0;
    setLatencySamples (N);
    sMix.reset (sr, 0.03); sMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
    sOut.reset (sr, 0.03); sOut.setCurrentAndTargetValue (Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

// How much each source may stick out where, before it is called harsh (dB, added to the threshold): a voice's
// formants are its own, its 2-5 kHz edge is where harshness lives; a guitar's body is broad, its pick at 2-3 kHz;
// a bowed string's rosin rasp at 2.5-4 kHz; a reed's nasal honk around 1-2 kHz and its fizz at 5-8 kHz
float MettaProcessor::tolerance (float hz, int source) const
{
    auto bump = [hz] (float f, float gainDb, float octaves) { const float d = std::log2 (jmax (1.0f, hz) / f) / octaves; return gainDb * std::exp (-d * d); };
    switch (source)
    {
        case 1:  return bump (150.0f, 2.5f, 1.2f) + bump (2600.0f, -1.5f, 0.7f) + bump (7000.0f, 1.0f, 0.8f);
        case 2:  return bump (450.0f, 2.0f, 1.0f) + bump (3200.0f, -2.0f, 0.6f) + bump (1200.0f, -0.5f, 0.5f);
        case 3:  return bump (1500.0f, -2.0f, 0.6f) + bump (6500.0f, -1.0f, 0.6f) + bump (300.0f, 1.5f, 1.0f);
        // a mix: its kick, bass and the voices' bodies are its own; harshness lives in 2-5 kHz
        case 4:  return bump (90.0f, 4.0f, 1.5f) + bump (400.0f, 2.0f, 1.2f) + bump (3500.0f, -1.0f, 0.8f) + bump (12000.0f, 1.5f, 0.8f) + 1.0f;
        default: return bump (350.0f, 2.0f, 1.2f) + bump (3200.0f, -2.0f, 0.8f) + bump (11000.0f, 1.0f, 0.8f);
    }
}

void MettaProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    bypassedNow.store (true);
    // (the host delays the bypassed sound by the reported latency itself)
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
}

void MettaProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals nd;
    bypassedNow.store (false);
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || fft == nullptr) return;
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    const bool delta = apvts.getRawParameterValue ("noiseon")->load() > 0.5f;
    sMix.setTargetValue (apvts.getRawParameterValue ("mix")->load());
    sOut.setTargetValue (Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    float* io[2] = { buffer.getWritePointer (0), buffer.getWritePointer (1) };
    float peak = 0.0f, mIn[2] {}, mOut[2] {};
    // the de-esser's settings
    const bool deessOn = apvts.getRawParameterValue ("valveon")->load() > 0.5f;
    const float essHz = apvts.getRawParameterValue ("sag")->load(), essAmt = apvts.getRawParameterValue ("vdrive")->load();
    const float essRange = apvts.getRawParameterValue ("bias")->load();
    if (std::abs (essHz - lastEssHz) > 1.0f)
    {
        lastEssHz = essHz;
        dsHp.set (true, essHz / 1.35, sr); dsLp.set (false, essHz * 1.6, sr);
        for (auto& b : split) b.set (false, essHz / 1.5, sr);   // (what is turned down: from a little below the S up)
    }
    auto coefS = [this] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); };
    const float eAtk = coefS (0.0003), eRel = coefS (0.03), gAtk = coefS (0.0005), gRel = coefS (0.05);
    const float essThr = 4.0f - 14.0f * essAmt, essScale = jmin (1.0f, essAmt * 6.0f);   // (Amount 0: off)
    const int lookBack = jmax (1, N - (int) (0.0015 * sr));   // (the gain is used 1.5 ms before its S reaches the output)
    for (int i = 0; i < n; ++i)
    {
        float y[2];
        for (int c = 0; c < 2; ++c)
        {
            const float x = io[c][i];
            mIn[c] += x * x;
            inBuf[(size_t) c][(size_t) (N - hop + cnt)] = x;
            y[c] = outAcc[(size_t) c][(size_t) cnt];
        }
        // the de-esser listens to the sound as it comes in: the S band against the voice's body
        {
            const float m = 0.5f * (io[0][i] + io[1][i]);
            const float sb = dsLp.process (dsHp.process (m)), bb = bodyLp.process (bodyHp.process (m));
            eSib += (sb * sb > eSib ? eAtk : eRel) * (sb * sb - eSib);
            eBody += (bb * bb > eBody ? eAtk : eRel) * (bb * bb - eBody);
            const float ratio = 10.0f * std::log10 ((eSib + 1.0e-12f) / (eBody + 1.0e-12f));
            const float target = (deessOn && eSib > 2.5e-7f) ? jmin (essRange, jmax (0.0f, ratio - essThr) * 0.8f * essScale) : 0.0f;   // (S above -66 dB)
            dsGain += (target > dsGain ? gAtk : gRel) * (target - dsGain);
            gRing[(size_t) gPos] = dsGain;
        }
        const float gd = gRing[(size_t) ((gPos - lookBack + N) % N)];
        if (++gPos >= N) gPos = 0;
        if (gd > 0.01f)   // the S's turned down: the band from a little below them up, on what is going out
        {
            const float keep = Decibels::decibelsToGain (-gd);
            for (int c = 0; c < 2; ++c) { const float high = y[c] - split[c].process (y[c]); y[c] -= (1.0f - keep) * high; }
        }
        else for (int c = 0; c < 2; ++c) split[c].process (y[c]);
        deessNow = gd;
        // the dry sound, delayed as the processed one is (N samples), for Mix and Delta
        const float mix = sMix.getNextValue(), og = sOut.getNextValue();
        for (int c = 0; c < 2; ++c)
        {
            auto& d = delay[(size_t) c];
            const float dry = d[(size_t) delayPos];
            d[(size_t) delayPos] = io[c][i];
            const float wet = y[c];
            const float o = (delta ? (dry - wet) : (dry + mix * (wet - dry))) * og;
            io[c][i] = o;
            mOut[c] += o * o;
            peak = jmax (peak, std::abs (o));
        }
        if (++delayPos >= N) delayPos = 0;
        if (++cnt >= hop) { cnt = 0; processFrame(); }
    }
    for (int c = 0; c < 2; ++c) { meterIn[c].store (mIn[c] / (float) jmax (1, n)); meterOut[c].store (mOut[c] / (float) jmax (1, n)); }
    peakOut.store (peak);
    grDb.store (heardNow + 0.3f * deessNow);   // (Love's glow: how deep it works on the harshness, and a little of the de-esser)
}

void MettaProcessor::processFrame()
{
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const bool smoothOn = P ("consoleon") > 0.5f, learning = P ("tapeon") > 0.5f;
    const float love = P ("drift"), sharp = P ("glue"), speed = P ("wow");
    const float lowHz = jmin (P ("cdrive"), P ("hum")), highHz = jmax (P ("cdrive"), P ("hum"));
    const float essHz = P ("sag");
    const int source = jlimit (0, 4, roundToInt (P ("vtype")));
    const float frameT = (float) hop / (float) sr;
    auto coef = [frameT] (float tau) { return 1.0f - std::exp (-frameT / jmax (1.0e-4f, tau)); };

    // 1. the frame, windowed, into bands (both channels); the bands' power, the channels together
    const float norm = 1.0f / std::pow (0.6366f * (float) N * 0.5f, 2.0f);   // (a full-scale sine reads 0 dB)
    for (int c = 0; c < 2; ++c)
    {
        auto& s = spec[c]; const auto& in = inBuf[(size_t) c];
        for (int i = 0; i < N; ++i) s[(size_t) i] = in[(size_t) i] * win[(size_t) i];
        std::fill (s.begin() + N, s.end(), 0.0f);
        fft->performRealOnlyForwardTransform (s.data(), true);
    }
    double frameEnergy = 0.0;
    std::vector<float>& S = gain;   // (reused: the frame's own level per band, dB)
    for (int k = 0; k < K; ++k)
    {
        float pw = 0.0f;
        for (int c = 0; c < 2; ++c) { const float re = spec[c][(size_t) (2 * k)], im = spec[c][(size_t) (2 * k + 1)]; pw += 0.5f * (re * re + im * im); }
        pw *= norm; frameEnergy += pw;
        S[(size_t) k] = 10.0f * std::log10 (pw + 1.0e-12f);
        // what it listens to: quick to rise, a little slower to fall (a ring is heard, a click is not chased)
        auto& d = det[(size_t) k];
        d += (S[(size_t) k] > d ? 0.7f : 0.35f) * (S[(size_t) k] - d);
    }
    const bool sounding = 10.0 * std::log10 (frameEnergy + 1.0e-12) > -70.0;
    quietFrames = sounding ? 0 : quietFrames + 1;

    // 2. a voice or an instrument is a row of harmonics with gaps between them: what is heard as its tone is the line
    // over the tops of the harmonics (its envelope), so that is what is compared - every harmonic is not a ring.
    // The envelope: the loudest band within 160 Hz either side, then smoothed over the same width
    const int eh = jmax (2, (int) std::ceil (160.0 * N / sr));
    for (int k = 0; k < K; ++k)
    {
        float m = -200.0f;
        for (int j = jmax (0, k - eh); j <= jmin (K - 1, k + eh); ++j) m = jmax (m, det[(size_t) j]);
        cutDb[(size_t) k] = m;   // (reused as work)
    }
    prefix[0] = 0.0f;
    for (int k = 0; k < K; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + cutDb[(size_t) k];
    for (int k = 0; k < K; ++k)
    {
        const int lo = jmax (0, k - eh), hi = jmin (K - 1, k + eh);
        env[(size_t) k] = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (float) (hi - lo + 1);
    }
    // the smooth shape it is held to: the envelope's neighbourhood, a stretch of octaves wide (broad when Sharpness is low)
    const float oct = 1.5f - 1.15f * sharp;   // 1.5 .. 0.35 octaves
    const float spanUp = std::pow (2.0f, oct * 0.5f) - 1.0f;
    prefix[0] = 0.0f;
    for (int k = 0; k < K; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + env[(size_t) k];
    for (int k = 1; k < K; ++k)
    {
        const int h = jmax (eh + 1, (int) ((float) k * spanUp));
        const int lo = jmax (1, k - h), hi = jmin (K - 1, k + h);
        shapeDb[(size_t) k] = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (float) (hi - lo + 1);
    }
    shapeDb[0] = shapeDb[1];

    // Learn: what sticks out normally, for this voice or instrument (its own fingerprint), learned while it plays
    if (learning && ! wasLearning) { learnSum.fill (0.0); learnCount.fill (0); }
    if (learning && sounding)
        for (int k = 1; k < K; ++k)
        {
            const int b = (int) bandOf[(size_t) k];
            learnSum[(size_t) b] += env[(size_t) k] - shapeDb[(size_t) k]; learnCount[(size_t) b] += 1;
        }
    if (! learning && wasLearning)
    {
        int total = 0; for (auto c : learnCount) total += c;
        if (total > 2000)   // (about 2 s of sound or more)
        {
            for (int b = 0; b < learnBands; ++b) learned[(size_t) b] = learnCount[(size_t) b] > 0 ? (float) (learnSum[(size_t) b] / learnCount[(size_t) b]) : 0.0f;
            hasLearned.store (true);
        }
        if (essFrames > 40)   // (about 0.2 s of S's or more): the de-esser goes to the middle of their energy
        {
            double total = 0.0;
            for (int k = 1; k < K; ++k) if (binHz[(size_t) k] > 3000.0f && binHz[(size_t) k] < 12000.0f) total += essAcc[(size_t) k];
            double run = 0.0;
            for (int k = 1; k < K; ++k)
                if (binHz[(size_t) k] > 3000.0f && binHz[(size_t) k] < 12000.0f && (run += essAcc[(size_t) k]) >= total * 0.5)
                { pendingEss.store (jlimit (3000.0f, 12000.0f, binHz[(size_t) k])); triggerAsyncUpdate(); break; }
        }
    }
    if (learning && ! wasLearning) { std::fill (essAcc.begin(), essAcc.end(), 0.0); essFrames = 0; }
    wasLearning = learning; learningNow.store (learning);
    const bool useLearned = hasLearned.load();

    // 3. what sticks out, beyond what is normal for this source (and for this voice, once learned), inside the focus
    const float thr = 10.5f - 6.0f * love, depth = 0.25f + 0.35f * love, cap = 6.0f * love;   // (gentle: sweetening, not surgery)
    const float lowEdge = std::log2 (lowHz), highEdge = std::log2 (highHz);
    for (int k = 0; k < K; ++k)
    {
        const float f = binHz[(size_t) k];
        float target = 0.0f;
        if (smoothOn && sounding && k > 0 && env[(size_t) k] > -96.0f)
        {
            const float lf = std::log2 (jmax (1.0f, f));
            const float inFocus = jlimit (0.0f, 1.0f, jmin (lf - lowEdge, highEdge - lf) * 6.0f + 0.5f);   // (soft edges, 1/6 octave)
            if (inFocus > 0.0f)
            {
                float r = env[(size_t) k] - shapeDb[(size_t) k] - tolerance (f, source);
                if (useLearned) r -= 0.8f * jmax (0.0f, learned[(size_t) bandOf[(size_t) k]]);
                target = inFocus * jmin (cap, jmax (0.0f, r - thr) * depth) * (source == 4 ? 0.6f : 1.0f);   // (a mix: gentler still)
            }
        }
        cutDb[(size_t) k] = target;
    }
    // (a cut never one band alone: spread a little across its neighbours, so it sounds like a gentle dip, not a hole)
    for (int pass = 0; pass < 2; ++pass)
    {
        float prev = cutDb[0];
        for (int k = 1; k < K - 1; ++k) { const float cur = cutDb[(size_t) k]; cutDb[(size_t) k] = jmax (cur, 0.25f * prev + 0.5f * cur + 0.25f * cutDb[(size_t) k + 1]); prev = cur; }
    }
    // Speed: how quickly a cut comes and goes
    const float atk = coef (0.030f - 0.027f * speed), rel = coef (0.40f - 0.36f * speed);
    float deepest = 0.0f; double wSum = 1.0e-12, wCut = 0.0;
    for (int k = 0; k < K; ++k)
    {
        auto& c = cutSm[(size_t) k];
        c += (cutDb[(size_t) k] > c ? atk : rel) * (cutDb[(size_t) k] - c);
        if (binHz[(size_t) k] > 150.0f) deepest = jmax (deepest, c);
        if (c > 0.15f && binHz[(size_t) k] > lowHz && binHz[(size_t) k] < highHz)   // (how deep it is working, where it works)
        { const double pw = std::pow (10.0, env[(size_t) k] * 0.1); wSum += pw; wCut += pw * c; }
    }
    smoothNow += (deepest > smoothNow ? 0.5f : coef (0.25f)) * (deepest - smoothNow);
    const float heardCut = (float) (wCut / wSum);
    heardNow += (heardCut > heardNow ? 0.5f : coef (0.2f)) * (heardCut - heardNow);

    // 4. (the de-esser works sample by sample in processBlock.) While learning: where this voice's S's are -
    // the frames whose 4-14 kHz stands well above the body, their spectrum added up
    if (learning && sounding)
    {
        double hf = 0.0, body = 1.0e-12;
        for (int k = 1; k < K; ++k)
        {
            const float f = binHz[(size_t) k];
            if (f > 4000.0f && f < 14000.0f) hf += std::pow (10.0, S[(size_t) k] * 0.1);
            else if (f > 250.0f && f < 3000.0f) body += std::pow (10.0, S[(size_t) k] * 0.1);
        }
        if (hf / body > 1.5)
        {
            for (int k = 1; k < K; ++k) essAcc[(size_t) k] += std::pow (10.0, S[(size_t) k] * 0.1);
            ++essFrames;
        }
    }

    // 5. the gains, and the frame put back together
    const float essLo = std::log2 (essHz / 2.2f), essHi = std::log2 (essHz / 1.2f);   // (for the picture: where the de-esser bites)
    for (int k = 0; k < K; ++k) gain[(size_t) k] = Decibels::decibelsToGain (-cutSm[(size_t) k]);
    for (int c = 0; c < 2; ++c)
    {
        auto& s = spec[c];
        for (int k = 0; k < K; ++k) { s[(size_t) (2 * k)] *= gain[(size_t) k]; s[(size_t) (2 * k + 1)] *= gain[(size_t) k]; }
        fft->performRealOnlyInverseTransform (s.data());
        auto& acc = outAcc[(size_t) c];
        std::copy (acc.begin() + hop, acc.end(), acc.begin());
        std::fill (acc.end() - hop, acc.end(), 0.0f);
        for (int i = 0; i < N; ++i) acc[(size_t) i] += s[(size_t) i] * win[(size_t) i] * 0.5f;   // (sqrt-Hann twice is a Hann: at 75 % overlap they sum to 2)
        auto& in = inBuf[(size_t) c];
        std::copy (in.begin() + hop, in.end(), in.begin());
    }

    // 6. the picture for the spectrum window, some 30 times a second
    if (++viewTick >= jmax (1, (int) (0.033 * sr / hop)))
    {
        viewTick = 0;
        const SpinLock::ScopedTryLockType tl (viewLock);
        if (tl.isLocked())
        {
            auto& v = viewOut;
            v.in.resize (viewPoints); v.shape.resize (viewPoints); v.cut.resize (viewPoints);
            for (int i = 0; i < viewPoints; ++i)
            {
                const float f = 20.0f * std::pow (1000.0f, (float) i / (float) (viewPoints - 1));
                const float kf = jlimit (1.0f, (float) K - 2.0f, f * (float) N / (float) sr);
                const int k0 = (int) kf; const float t = kf - (float) k0;
                auto at = [&] (const std::vector<float>& a) { return a[(size_t) k0] + t * (a[(size_t) k0 + 1] - a[(size_t) k0]); };
                // (the trace falls back slowly, as a meter's would)
                const float now = at (env);   // (the trace: the line over the harmonics' tops, as it is compared)
                viewIn[(size_t) i] = now > viewIn[(size_t) i] ? now : viewIn[(size_t) i] - 1.2f;
                v.in[(size_t) i] = viewIn[(size_t) i];
                v.shape[(size_t) i] = at (shapeDb);
                const float lf = std::log2 (f);
                v.cut[(size_t) i] = at (cutSm) + jlimit (0.0f, 1.0f, (lf - essLo) / (essHi - essLo)) * deessNow;
            }
            v.smoothDb = smoothNow; v.deessDb = deessNow; v.learning = learning; v.learned = useLearned;
            v.live = (float) quietFrames * frameT < 0.3f;   // (silence for a moment: the chart lies still)
            viewFresh = true;
        }
    }
}

bool MettaProcessor::getSpectrumView (SpectrumView& out)
{
    const SpinLock::ScopedLockType l (viewLock);
    if (! viewFresh) return false;
    out = viewOut; viewFresh = false;
    return true;
}

void MettaProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (hasLearned.load())   // the learned shape goes with the project
    {
        String s; for (auto v : learned) s << String (v, 2) << " ";
        state.setProperty ("learned", s.trim(), nullptr);
    }
    else state.removeProperty ("learned", nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void MettaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    settlingUntil.store (Time::getMillisecondCounterHiRes() + 500.0);   // (the saved knobs stay as they were)
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = ValueTree::fromXml (*xml);
    const auto tokens = StringArray::fromTokens (tree.getProperty ("learned").toString(), " ", "");
    if (tokens.size() == learnBands)
    {
        for (int b = 0; b < learnBands; ++b) learned[(size_t) b] = tokens[b].getFloatValue();
        hasLearned.store (true);
    }
    tree.removeProperty ("learned", nullptr);
    apvts.replaceState (tree);
}

AudioProcessorEditor* MettaProcessor::createEditor() { return new ArtifactsEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MettaProcessor(); }
