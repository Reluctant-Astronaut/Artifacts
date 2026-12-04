#pragma once

#include "ArtifactsProcessor.h"
#include <atomic>
#include <array>
#include <vector>

// Mettā: a de-harsher for voices and acoustic instruments. It hears the sound's own tonal shape and, many times a
// second, gently turns down the narrow peaks that stick out of it (ringing, honk, whistle, harshness) only while they
// stick out; with a de-esser for the S's.
//   Harshness - where it works (the focus, marked on the chart with the mouse, like Cubase's locators),
//               Sharpness (broad areas .. narrow rings only), Speed (slow and smooth .. quick)
//   Love      - the hero: how much. Too little and the harsh rings stay; too much and the sound goes dull. Around
//               12 o'clock is the sweet spot. It sets Sharpness, Speed and the de-esser's Amount as it turns.
//   De-ess    - Amount, Frequency (where the S's are), Range (the most it takes)
//   Output    - Source (Voice, Guitar, Strings, Reed, Bus - a whole mix: what it expects to hear), Learn (it learns the sound's own
//               shape, so what is normal for this voice or instrument is left alone), Delta (hear only what is taken
//               away), Mix, Output
// How: the sound is taken apart into 512 narrow bands (a short-time Fourier transform, 1024 points at 44.1/48 kHz,
// 21 ms of latency, reported to the host), every 5 ms; each band is compared with the smooth shape around it; what
// sticks out is turned down, and the sound put back together (perfect reconstruction: with nothing taken it nulls).
// Shared editor slots: consoleon/glue/wow (Harshness), cdrive/hum (the focus, from the chart), drift (Love),
// valveon/vdrive/sag/bias (De-ess), vtype Source, tapeon Learn, noiseon Delta, mix, output
class MettaProcessor : public ArtifactsProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    MettaProcessor();
    ~MettaProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Metta"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    bool getSpectrumView (SpectrumView&) override;
    bool isEngaged() const override { return ! bypassedNow.load(); }

    // what Love sets at a position (0..1), for a source (0 voice, 1 guitar, 2 strings, 3 reed, 4 bus): Sharpness, Speed, De-ess
    struct LoveSettings { float sharpness, speed, deess; };
    static LoveSettings loveCurve (float love, int source);

    static constexpr int viewPoints = 360, learnBands = 120;

private:
    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void processFrame();
    float tolerance (float hz, int source) const;

    double sr = 48000.0;
    int N = 1024, hop = 256, K = 513, order = 10, cnt = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win;                                  // sqrt-Hann: analysis and synthesis
    std::array<std::vector<float>, 2> inBuf, outAcc, delay;  // per channel
    int delayPos = 0;
    std::vector<float> spec[2];                              // FFT work, 2N each
    std::vector<float> det, env, shapeDb, cutDb, cutSm, gain, prefix, binHz, view, bandOf;
    float deessNow = 0.0f, smoothNow = 0.0f, heardNow = 0.0f;
    // the de-esser works sample by sample, not frame by frame: quick as a hardware one, and, since the processed sound
    // is late by the transform's 21 ms anyway, it hears each S 1.5 ms before it arrives (look-ahead)
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set (bool high, double hz, double rate)
        {
            const double w = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, rate * 0.45, hz) / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
            const double a0 = 1 + al;
            b0 = (high ? (1 + cw) : (1 - cw)) / 2 / a0; b1 = (high ? -(1 + cw) : (1 - cw)) / a0; b2 = b0; a1 = -2 * cw / a0; a2 = (1 - al) / a0;
        }
        float process (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
        void reset() { z1 = z2 = 0; }
    };
    Biquad dsHp, dsLp, bodyHp, bodyLp, split[2];
    float eSib = 0.0f, eBody = 0.0f, dsGain = 0.0f, lastEssHz = -1.0f;
    std::vector<float> gRing; int gPos = 0;
    // Learn also finds where this voice's S's are, and sets the de-esser's Frequency there
    std::vector<double> essAcc; int essFrames = 0;
    std::atomic<float> pendingEss { 0.0f };
    std::atomic<bool> loveDirty { false };
    // Learn
    std::array<double, learnBands> learnSum {};
    std::array<int, learnBands> learnCount {};
    std::array<float, learnBands> learned {};
    std::atomic<bool> hasLearned { false }, learningNow { false };
    bool wasLearning = false;
    int quietFrames = 0;
    // the spectrum window's picture: written by the audio thread, read by the editor
    juce::SpinLock viewLock;
    SpectrumView viewOut;
    bool viewFresh = false;
    int viewTick = 0;
    std::vector<float> viewIn;
    juce::SmoothedValue<float> sMix, sOut;
    std::atomic<bool> bypassedNow { false };
    std::atomic<float> pendingLove { 0.5f };
    std::atomic<double> settlingUntil { 0.0 };
};
