#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "AnalogDSP.h"
#include "ArtifactsProcessor.h"
#include <deque>

// Kintsugi: an imaginary analog chain for one track (or the mix bus):
// a console channel (line amp, transformer iron, hum, bus glue),
// a valve stage (ECC82 / ECC83 / EL84), and a reel-to-reel machine
// (tape saturation, head bump, wow, flutter, tape age).
class StripProcessor : public ArtifactsProcessor
{
public:
    StripProcessor();
    ~StripProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();


private:
    void processChunk (float* L, float* R, int n);
    void updateFilters();
    void applyTolerances();

    double sr = 44100.0;
    int maxBlock = 512;
    std::atomic<int> currentProgram { 0 };   // read by the host from any thread

    static constexpr int osOrder = 2;   // 4x oversampling around everything that saturates
    juce::dsp::Oversampling<float> oversampling { 2, osOrder, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false };
    juce::AudioBuffer<float> chunkBuf, dryBuf;

    // ---- latency & tape transport ----
    using Interp = juce::dsp::DelayLineInterpolationTypes::Lagrange3rd;
    juce::dsp::DelayLine<float, Interp> transport { 4096 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 8192 };
    float tapeBaseDelay = 0.0f;   // base-rate samples; chosen so total latency is a whole number
    static constexpr int chunkSize = 64;
    float modArr[chunkSize + 1] {}, azArr[chunkSize + 1] {};
    float lastMod = 0.0f, lastAz = 0.0f;
    int totalLatency = 0;

    // ---- per-channel tolerances (each console channel number is slightly different) ----
    struct Tolerance
    {
        float gain[2] { 1.0f, 1.0f };
        float driveScale = 1.0f, asym = 0.0f, ironFreq = 1.0f, hfFreq = 1.0f, azimuth = 0.0f, humPhase = 0.0f;
    } tol;
    int appliedChannel = -1;

    // ---- console ----
    analog::OnePoleLP ironLP[2], transLP[2];
    double humPhase = 0.0;
    analog::Wander humWobble;

    // ---- valve ----
    analog::OnePoleHP valveDC[2];
    analog::OnePoleLP millerLP[2];
    analog::Follower sagEnv[2];
    juce::dsp::StateVariableTPTFilter<float> valveTone;
    float heatAcc = 0.0f;

    // ---- tape ----
    juce::dsp::IIR::Filter<float> preEmph[2], deEmph[2], headBump[2], lowEnd[2];
    juce::dsp::StateVariableTPTFilter<float> tapeHF;
    analog::OnePoleLP scrapeLP;
    int appliedSpeed = -1;
    double wowPh1 = 0.0, wowPh2 = 0.0, flutPh1 = 0.0, flutPh2 = 0.0;
    analog::Wander wowWander, azWander, wowRate;
    analog::Noise scrapeNoise;

    // ---- drift ----
    analog::Wander dGain, dTone, dSpeed, dSat, dBias, dBalL, dBalR;

    // ---- the Console's preamp (in the manner of a Neve 1073): stepped gain, its 18 dB/octave low cut, a class-A stage
    // and its input transformer (the lows saturate first and bloom a little) ----
    struct HPF3 { double b0=1,b1=0,b2=0,a1=0,a2=0, z1=0,z2=0, p=0, zp=0, xp=0;   // 2nd + 1st order: 18 dB/octave
        void set (double hz, double rate)
        {
            const double w = juce::MathConstants<double>::twoPi * hz / rate, cw = std::cos (w), al = std::sin (w) / 2.0;   // (Q 1: the 3rd-order Butterworth's pair)
            const double a0 = 1 + al; b0 = (1 + cw) / 2 / a0; b1 = -(1 + cw) / a0; b2 = b0; a1 = -2 * cw / a0; a2 = (1 - al) / a0;
            p = std::exp (-w);
        }
        float process (float x)
        {
            const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y;
            const double h = 0.5 * (1.0 + p) * (y - xp) + p * zp; xp = y; zp = h;   // (one-pole high-pass)
            return (float) h;
        }
        void reset() { z1 = z2 = zp = xp = 0; } };
    HPF3 preHP[2]; int preHpIdx = -1;
    // the 1073's three-band EQ, after its gain and low cut: a low shelf (35/60/110/220 Hz) with the hardware's small
    // overshoot, a broad mid bell (360 Hz - 7.2 kHz, narrowing as it is turned up) and a gentle 12 kHz shelf
    struct Biquad { double b0=1,b1=0,b2=0,a1=0,a2=0, z1=0,z2=0;
        float process (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
        void reset() { z1 = z2 = 0; } };
    Biquad eqLo[2], eqMid[2], eqHi[2];
    float eqSet[5] { 99.0f, 99.0f, 99.0f, 99.0f, 99.0f };   // (the settings the coefficients were made for)
    bool eqFlat = true;
    std::atomic<float> *pEqLow = nullptr, *pEqLowF = nullptr, *pEqMid = nullptr, *pEqMidF = nullptr, *pEqHigh = nullptr;
    void setEq (double rate);
    analog::OnePoleLP preIronLP[2], preTopLP[2];
    analog::OnePoleHP preDC[2];
    juce::SmoothedValue<float> sPreGain, sPreOn;
    std::atomic<float> *pPreOn = nullptr, *pPreGain = nullptr, *pPreHpf = nullptr;

    // ---- glue (bus compressor) ----
    analog::OnePoleHP glueSC[2];
    float glueEnvDb = 0.0f, glueRms = 0.0f, glueRef = 0.004f, glueShort = 0.0f, glueMakeup = 0.0f;   // (glueRef: the material's own level, learned)

    // ---- output ----
    analog::OnePoleHP outDC[2];
    // ---- auto gain (the Console): loudness in and out over seconds, the processed path brought back to the input's level ----
    std::atomic<float>* pAutoGain = nullptr;
    float agHp[2][2] {}, agSh[2][2] {};   // [in/out][channel]: the K-weighting's states
    float loudIn = 0.0f, loudOut = 0.0f, autoGain = 1.0f;

    // ---- smoothed controls ----
    juce::SmoothedValue<float> sConsoleDrive, sHum, sGlue, sDrift,
                               sValveDrive, sBias, sSag, sValveMix, sTone,
                               sTapeSat, sWow, sFlutter, sWear, sMix, sOut,
                               sConsoleOn, sValveOn, sTapeOn;

    std::atomic<float> *pConsoleDrive, *pXfmr, *pHum, *pChannel, *pGlue, *pDrift,
                       *pValveDrive, *pBias, *pSag, *pValveType, *pTone, *pValveMix,
                       *pSpeed, *pTapeSat, *pWow, *pFlutter, *pWear,
                       *pMix, *pOutput, *pConsoleOn, *pValveOn, *pTapeOn;

    std::deque<std::atomic<float>> fixedValues;   // controls this plugin does not have: they sit at a fixed value

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StripProcessor)
};
