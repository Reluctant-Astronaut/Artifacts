// Reluctant Astronaut Acoustics - real-time correction engine (used by the plugin and the Hi-Fi player).
// Filters are designed on a background thread whenever the profile or a setting changes, then
// handed to a zero-latency partitioned convolver (JUCE crossfades between old and new filters).
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <rc/fir.h>
#include <rc/rew.h>
#include <array>
#include <optional>

namespace obp {

// Choices for "Correct down to" (index 0 = automatic).
inline const juce::StringArray& lowLimitNames() { static const juce::StringArray n { "Auto (from measurement)", "80 Hz", "70 Hz", "60 Hz", "50 Hz", "40 Hz" }; return n; }
inline double lowLimitHzFor (int index) { const double hz[] = { 0, 80, 70, 60, 50, 40 }; return hz[juce::jlimit (0, 5, index)]; }

struct EngineSettings
{
    bool headphones = false;
    rc::Target speakerTarget = rc::Target::Flat;
    rc::Target headphoneTarget = rc::Target::HarmanOE2018;
    double bassDb = 0, tiltDbPerOct = 0, phaseAmount = 1.0, maxBoostDb = 6.0;
    rc::PhaseMode phaseMode = rc::PhaseMode::Linear;
    std::array<rc::TrimBand, 5> trim {}; // the user's tweaks for the current listening mode
    double amount = 1.0;                 // share of the automatic correction (0..1)
    double lowLimitHz = 0;               // correct down to (0 = automatic)
    bool useRewEq = false;               // use an EQ designed in REW instead of our own correction
    std::vector<rc::RewFilter> rewL, rewR;

    bool operator== (const EngineSettings& o) const
    {
        return headphones == o.headphones && speakerTarget == o.speakerTarget && headphoneTarget == o.headphoneTarget
            && bassDb == o.bassDb && tiltDbPerOct == o.tiltDbPerOct && phaseAmount == o.phaseAmount
            && maxBoostDb == o.maxBoostDb && phaseMode == o.phaseMode && trim == o.trim && amount == o.amount && lowLimitHz == o.lowLimitHz
            && useRewEq == o.useRewEq && rewL == o.rewL && rewR == o.rewR;
    }
    bool operator!= (const EngineSettings& o) const { return ! (*this == o); }
};

class CorrectionEngine : private juce::Thread
{
public:
    CorrectionEngine() : juce::Thread ("RA Acoustics filter design") { startThread (juce::Thread::Priority::low); }
    ~CorrectionEngine() override { signalThreadShouldExit(); notify(); stopThread (4000); }

    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
        convolver.prepare (spec);
        dryDelay.prepare (spec);
        dryDelay.setMaximumDelayInSamples ((int) rc::firLengthFor (std::max (sampleRate, 48000.0)) + 16);
        dryBuffer.setSize (2, maxBlock);
        wetMix.reset (sampleRate, 0.05); dryGain.reset (sampleRate, 0.05); outGain.reset (sampleRate, 0.05);
        prepared = true;
        requestRebuild();
    }

    void setProfile (std::optional<rc::Profile> p)
    {
        { const juce::ScopedLock sl (lock); profile = std::move (p); }
        requestRebuild();
    }

    void setSettings (const EngineSettings& s)
    {
        { const juce::ScopedLock sl (lock); if (s == settings) return; settings = s; }
        requestRebuild();
    }

    // Correction on/off (A/B). With level matching, "off" is turned down to the same perceived
    // level as "on", so the comparison is about tone, not loudness.
    void setEnabled (bool on) { enabled = on; }
    void setLevelMatch (bool on) { levelMatch = on; }
    void setOutputGainDb (float db) { outputDb = db; }

    int getLatencySamples() const { return latency.load(); }
    bool isActive() const { return haveFilter.load(); }

    // Copy of the latest design (for drawing). Thread safe.
    std::optional<rc::Correction> getCorrection() const { const juce::ScopedLock sl (lock); return correction; }
    std::optional<rc::Profile> getProfile() const { const juce::ScopedLock sl (lock); return profile; }
    EngineSettings getSettings() const { const juce::ScopedLock sl (lock); return settings; }

    std::function<void()> onDesignChanged; // called on the message thread

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (! prepared || buffer.getNumChannels() < 2) return;
        const bool active = haveFilter.load();
        wetMix.setTargetValue (enabled && active ? 1.0f : 0.0f);
        dryGain.setTargetValue (levelMatch && active ? juce::Decibels::decibelsToGain (dryMatchDb.load()) : 1.0f);
        outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb.load()));
        dryDelay.setDelay ((float) latency.load());

        for (int c = 0; c < 2; ++c) dryBuffer.copyFrom (c, 0, buffer, c, 0, numSamples);
        {
            juce::dsp::AudioBlock<float> dry (dryBuffer.getArrayOfWritePointers(), 2, (size_t) numSamples);
            dryDelay.process (juce::dsp::ProcessContextReplacing<float> (dry));
        }
        if (active)
        {
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), 2, (size_t) numSamples);
            convolver.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
        auto* l = buffer.getWritePointer (0); auto* r = buffer.getWritePointer (1);
        auto* dl = dryBuffer.getReadPointer (0); auto* dr = dryBuffer.getReadPointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            const float w = wetMix.getNextValue(), d = dryGain.getNextValue() * (1.0f - w), o = outGain.getNextValue();
            const float wl = active ? l[i] : 0.0f, wr = active ? r[i] : 0.0f;
            l[i] = (wl * w + dl[i] * d) * o;
            r[i] = (wr * w + dr[i] * d) * o;
        }
    }

    void requestRebuild() { dirty = true; notify(); }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            wait (-1);
            while (dirty.exchange (false) && ! threadShouldExit()) rebuild();
        }
    }

    void rebuild()
    {
        if (! prepared) return;
        std::optional<rc::Profile> prof; EngineSettings s;
        { const juce::ScopedLock sl (lock); prof = profile; s = settings; }

        rc::DesignParams dp;
        dp.bassDb = s.bassDb; dp.tiltDbPerOct = s.tiltDbPerOct; dp.phaseAmount = s.phaseAmount; dp.maxBoostDb = s.maxBoostDb;
        dp.trim.assign (s.trim.begin(), s.trim.end());
        dp.amount = s.amount;
        dp.lowLimitHz = s.lowLimitHz;
        std::optional<rc::Correction> corr;
        if (s.headphones) { dp.target = s.headphoneTarget; corr = rc::designHeadphones (dp); }
        else if (s.useRewEq)
        {
            if (! s.rewL.empty() || ! s.rewR.empty())
            {
                corr = rc::designFromRewEq (s.rewL.empty() ? s.rewR : s.rewL, s.rewR.empty() ? s.rewL : s.rewR, dp);
                if (prof)   // keep our time and level alignment between the speakers
                {
                    for (size_t c = 0; c < 2; ++c) { corr->channels[c].delayMs = prof->channels[c].delayMs; corr->channels[c].levelDb = prof->channels[c].levelDb; }
                    rc::finaliseCorrection (*corr);
                }
            }
        }
        else if (prof) { dp.target = s.speakerTarget; corr = rc::designSpeakers (*prof, dp); }

        if (! corr)
        {
            haveFilter = false;
            { const juce::ScopedLock sl (lock); correction.reset(); }
            postChange();
            return;
        }
        const double rate = fs;
        auto filters = rc::synthesise (*corr, rate, s.phaseMode);
        juce::AudioBuffer<float> ir (2, (int) filters.taps[0].size());
        for (int c = 0; c < 2; ++c) ir.copyFrom (c, 0, filters.taps[(size_t) c].data(), ir.getNumSamples());
        convolver.loadImpulseResponse (std::move (ir), rate, juce::dsp::Convolution::Stereo::yes,
                                       juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        latency = filters.latencySamples;
        dryMatchDb = (float) (corr->headroomDb + corr->loudnessDb);
        { const juce::ScopedLock sl (lock); correction = std::move (corr); }
        haveFilter = true;
        postChange();
    }

    void postChange()
    {
        juce::MessageManager::callAsync ([w = juce::WeakReference<CorrectionEngine> (this)]
        {
            if (auto* e = w.get()) if (e->onDesignChanged) e->onDesignChanged();
        });
    }

    juce::CriticalSection lock;
    std::optional<rc::Profile> profile;
    std::optional<rc::Correction> correction;
    EngineSettings settings;

    double fs = 48000;
    std::atomic<bool> prepared { false }, dirty { false }, haveFilter { false }, enabled { true }, levelMatch { true };
    std::atomic<int> latency { 0 };
    std::atomic<float> dryMatchDb { 0 }, outputDb { 0 };

    juce::dsp::Convolution convolver { juce::dsp::Convolution::NonUniform { 512 } };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 1 << 16 };
    juce::AudioBuffer<float> dryBuffer;
    juce::SmoothedValue<float> wetMix { 1.0f }, dryGain { 1.0f }, outGain { 1.0f };

    JUCE_DECLARE_WEAK_REFERENCEABLE (CorrectionEngine)
};

// Latency a given mode will have at a sample rate (known before the filters are built, so
// the host can be told immediately).
inline int latencyFor (rc::PhaseMode m, double fs) { return m == rc::PhaseMode::Linear ? (int) (rc::firLengthFor (fs) / 2) : 0; }

} // namespace obp
