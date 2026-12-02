#pragma once

#include "ArtifactsProcessor.h"
#include "AnalogDSP.h"
#include <atomic>

// Samadhi: a two-stage vocal compressor for a warm, fat, present voice ("right effort gives samadhi").
//   Fast   - a FET stage in the manner of the 1176: Input (how hard it is driven), Output, Attack, Release, Ratio
//            (4, 8, 12, 20, or all buttons in). It catches the peaks.
//   Saturation - a valve line stage and an output transformer between the two: mostly 2nd harmonic, a little more body in
//            the low end, the very top softened as it is driven. Gentle by design: colour, never grit.
//   Slow   - an optical stage in the manner of the LA-2A: Peak Reduction, Gain, Comp / Limit, Emphasis (the sidechain's
//            high-frequency trim). Its cell attacks in about 10 ms and lets go in two parts: half quickly, the rest
//            slowly - more slowly the longer it has been working. It evens out the rest.
//   Effort - the hero: one dial for the whole chain. It sets Input, Attack, Release, Ratio, Peak Reduction, Saturation and
//            the sidechain low cut together (the knobs turn with it); right effort, around 12 o'clock, is the sweet spot.
//   Auto gain - holds the loudness steady (the vocal as loud engaged as bypassed), so a comparison is honest. The two
//            stages' own Output / Gain, and the Output fader, are yours on top.
//   Sidechain - a low cut on what both stages listen to (plosives and rumble do not make them pump).
// Its controls use the shared editor's slots:
//   Fast:  consoleon (in), cdrive Input, wow Output, hum Attack, glue Release, xfmr Ratio
//   Slow:  valveon (in), vdrive Peak Reduction, sag Gain, vtype Mode, bias Emphasis
//   Hero:  drift Effort; tapeon Auto Gain.  Output: tsat Saturation, tone Sidechain, mix, output, meter (Fast / Slow / Out)
class SamadhiProcessor : public ArtifactsProcessor, private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater
{
public:
    SamadhiProcessor();
    ~SamadhiProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override { bypassedNow.store (true); }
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
    const juce::String getProgramName (int) override { return "Samadhi"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // for the panel: each stage's gain reduction (dB, positive), and whether the chain is working at all
    float getStageReduction (int stage) const override { return stage == 0 ? grFast.load() : grSlow.load(); }
    bool isEngaged() const override { return ! bypassedNow.load() && (fastOn.load() || slowOn.load()); }

    // what Effort sets, at a position e (0..1): the knobs' values, in their own units
    struct EffortSettings { float input, attack, release, ratio, peakReduction, warmth, sidechain; };
    static EffortSettings effortCurve (float e);

private:
    void parameterChanged (const juce::String& id, float value) override;
    void applyEffort (float e);   // (message thread) turns the knobs Effort sets
    void handleAsyncUpdate() override { applyEffort (pendingEffort.load()); }
    std::atomic<float> pendingEffort { 0.5f };

    double sr = 48000.0;
    // the fast stage: envelope (dB of reduction), sidechain filters
    float fastEnv = 0.0f;
    // the slow stage's optical cell: its reduction in two parts (one lets go quickly, one slowly), and its memory
    float optFast = 0.0f, optSlow = 0.0f, optMemory = 0.0f, optLight = 0.0f;
    // sidechain low cut (2 poles) and the opto's emphasis (a high shelf in its sidechain)
    double scHpZ[2][2] {}, scHpA1 = 0, scHpA2 = 0, scHpB0 = 1, scHpB1 = 0, scHpB2 = 0;
    float lastScHz = -1.0f;
    float empLp = 0.0f;
    // warmth: the transformer's body (a low shelf) and its softened top, per channel
    float bodyLp[2] {}, topLp[2] {}, dcBlock[2] {}, dcPrev[2] {};
    // auto gain: the loudness going in and coming out (K-weighted, slow), and the correction
    float loudIn = 0.0f, loudOut = 0.0f, autoGain = 1.0f, shortMs = 0.0f, refMs = 0.004f;
    float kHp[2][2] {}, kShelf[2][2] {};
    juce::SmoothedValue<float> sOut, sMix, sFastOut, sSlowGain;
    std::atomic<float> grFast { 0.0f }, grSlow { 0.0f };
    std::atomic<bool> bypassedNow { false }, fastOn { true }, slowOn { true };
    std::atomic<double> settlingUntil { 0.0 };   // (a project loading: Effort must not overwrite the knobs it saved)
    bool turning = false;                        // (Effort turning the knobs: their changes are not the person's)
};
