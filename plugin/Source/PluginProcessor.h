#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../shared/CorrectionEngine.h"
#include "../../shared/ProfileIO.h"

class RoomCorrectionProcessor : public juce::AudioProcessor,
                                private juce::AudioProcessorValueTreeState::Listener,
                                private juce::Timer
{
public:
    RoomCorrectionProcessor();
    ~RoomCorrectionProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Profiles
    juce::StringArray getProfileNames() const;
    juce::String getCurrentProfileName() const { return currentProfileFile.getFileNameWithoutExtension(); }
    void selectProfile (const juce::String& fileNameWithoutExtension);
    void refreshProfiles() { profileFiles = obp::listProfiles(); }

    // REW EQ (second opinion): filter-settings text files exported from Room EQ Wizard.
    void loadRewEq (const juce::Array<juce::File>& files);
    juce::String rewName, rewTextL, rewTextR;
    std::vector<rc::RewFilter> rewL, rewR;

    obp::CorrectionEngine engine;
    juce::StringArray hiddenCurves; // curves unticked in the display (saved with the project)
    juce::AudioProcessorValueTreeState apvts;

    // Tweak (trim EQ) parameter ids: separate sets for speakers and headphones.
    static constexpr int numTrimBands = 5;
    static juce::String trimId (bool headphones, int band, const char* what) { return juce::String (headphones ? "hp" : "spk") + "Trim" + juce::String (band + 1) + what; }
    void resetTrim (bool headphones);

    static const juce::StringArray speakerTargetNames, headphoneTargetNames, phaseModeNames;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void pushSettings();

    juce::Array<juce::File> profileFiles;
    juce::File currentProfileFile;
    double currentRate = 48000;
    std::atomic<bool> settingsDirty { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomCorrectionProcessor)
};
