// Reluctant Astronaut Acoustics - Acoustics Measure: audio engine.
// One device callback that can (a) play pink noise for the level check, (b) play a sweep and
// record the mic sample-locked to it, or (c) run the Hi-Fi player (system audio in -> correction
// -> speakers out).
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <rc/measure.h>
#include "../../shared/CorrectionEngine.h"

namespace ra {

class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    enum class Mode { Idle, Noise, Sweep, HiFi };

    // ---- level check
    void startNoise (int outChannel, int micChannel, float levelDb = -20.0f)
    {
        noiseGain = juce::Decibels::decibelsToGain (levelDb) * 3.0f; // pink generator RMS is ~0.3
        outCh = outChannel; micCh = micChannel;
        b0 = b1 = b2 = b3 = b4 = b5 = b6 = 0;
        mode = Mode::Noise;
    }

    // ---- sweep: plays `sweep` on outChannel and records micChannel, sample-locked.
    void startSweep (const rc::Sweep& s, int outChannel, int micChannel)
    {
        mode = Mode::Idle;
        signal = s.signal;
        recording.assign (signal.size(), 0.0f);
        outCh = outChannel; micCh = micChannel;
        pos = 0; done = false;
        mode = Mode::Sweep;
    }
    bool isSweepDone() const { return done.load(); }
    std::vector<float> takeRecording() { done = false; return std::move (recording); }
    float getProgress() const { return signal.empty() ? 0.0f : (float) pos.load() / (float) signal.size(); }

    // ---- Hi-Fi player
    void startHiFi (int outLeft, int outRight) { hifiL = outLeft; hifiR = outRight; mode = Mode::HiFi; }

    void stop() { mode = Mode::Idle; }
    void setPeakGuard (bool on) { peakGuard = on; }
    Mode getMode() const { return mode.load(); }

    // Mic meter (dBFS), for the level check and the clip warning.
    float getMicPeakDb() const { return micPeakDb.load(); }
    float getMicRmsDb() const { return micRmsDb.load(); }
    void setMeterChannel (int ch) { micCh = ch; }
    float getOutPeakDb() const { return outPeakDb.load(); }

    double getSampleRate() const { return sampleRate.load(); }
    obp::CorrectionEngine hifi;

    // ------------------------------------------------------------------ callback
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override
    {
        sampleRate = d->getCurrentSampleRate();
        blockSize = d->getCurrentBufferSizeSamples();
        scratch.setSize (2, blockSize * 2);
        hifi.prepare (sampleRate, blockSize * 2);
    }
    void audioDeviceStopped() override { if (mode == Mode::Sweep) mode = Mode::Idle; }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOut; ++c) if (out[c]) juce::FloatVectorOperations::clear (out[c], n);
        const int mc = micCh.load();
        const float* mic = (mc >= 0 && mc < numIn) ? in[mc] : nullptr;
        if (mic)
        {
            float pk = 0, sq = 0;
            for (int i = 0; i < n; ++i) { pk = std::max (pk, std::abs (mic[i])); sq += mic[i] * mic[i]; }
            const float pkDb = juce::Decibels::gainToDecibels (pk, -120.0f);
            const float rmsDb = juce::Decibels::gainToDecibels (std::sqrt (sq / (float) juce::jmax (1, n)), -120.0f);
            micPeakDb = std::max (pkDb, micPeakDb.load() - 0.6f);           // slow fall
            micRmsDb = 0.9f * micRmsDb.load() + 0.1f * rmsDb;
        }

        const int oc = outCh.load();
        float* o = (oc >= 0 && oc < numOut) ? out[oc] : nullptr;
        switch (mode.load())
        {
            case Mode::Noise:
                if (o) for (int i = 0; i < n; ++i) o[i] = pink() * noiseGain;
                break;
            case Mode::Sweep:
            {
                size_t p = pos.load();
                for (int i = 0; i < n && p < signal.size(); ++i, ++p)
                {
                    if (o) o[i] = signal[p];
                    recording[p] = mic ? mic[i] : 0.0f;
                }
                pos = p;
                if (p >= signal.size()) { mode = Mode::Idle; done = true; }
                break;
            }
            case Mode::HiFi:
            {
                if (n > scratch.getNumSamples()) break;
                for (int c = 0; c < 2; ++c)
                {
                    if (c < numIn && in[c]) scratch.copyFrom (c, 0, in[c], n);
                    else scratch.clear (c, 0, n);
                }
                hifi.process (scratch, n);
                // Peak guard: when the volume is turned up, very loud peaks are rounded off softly just
                // below full scale instead of clipping the SSL 18's outputs. Quieter music passes untouched.
                if (peakGuard.load())
                    for (int c = 0; c < 2; ++c)
                    {
                        auto* d = scratch.getWritePointer (c);
                        for (int i = 0; i < n; ++i)
                        {
                            const float a = std::abs (d[i]);
                            if (a > 0.84f) d[i] = std::copysign (0.84f + 0.14f * std::tanh ((a - 0.84f) / 0.14f), d[i]);
                        }
                    }
                float pk = 0;
                for (int c = 0; c < 2; ++c)
                {
                    const int dst = c == 0 ? hifiL.load() : hifiR.load();
                    if (dst >= 0 && dst < numOut && out[dst]) juce::FloatVectorOperations::copy (out[dst], scratch.getReadPointer (c), n);
                    pk = std::max (pk, scratch.getMagnitude (c, 0, n));
                }
                outPeakDb = std::max (juce::Decibels::gainToDecibels (pk, -120.0f), outPeakDb.load() - 0.6f);
                break;
            }
            case Mode::Idle: break;
        }
    }

private:
    float pink() // Paul Kellet's pink-noise filter on white noise
    {
        const float w = rng.nextFloat() * 2.0f - 1.0f;
        b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
        const float v = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
        b6 = w * 0.115926f;
        return v * 0.11f;
    }

    std::atomic<Mode> mode { Mode::Idle };
    std::atomic<int> outCh { 0 }, micCh { 0 }, hifiL { 0 }, hifiR { 1 };
    std::atomic<size_t> pos { 0 };
    std::atomic<bool> done { false }, peakGuard { false };
    std::atomic<float> micPeakDb { -120 }, micRmsDb { -120 }, outPeakDb { -120 };
    std::atomic<double> sampleRate { 48000 };
    int blockSize = 512;
    std::vector<float> signal, recording;
    juce::AudioBuffer<float> scratch;
    juce::Random rng;
    float noiseGain = 0.1f, b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
};

} // namespace ra
