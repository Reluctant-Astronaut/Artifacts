#pragma once
#include "PluginProcessor.h"
#include "../../shared/ResponsePlot.h"

class RoomCorrectionEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RoomCorrectionEditor (RoomCorrectionProcessor&);
    ~RoomCorrectionEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPlot();
    void refreshProfileBox();
    void updateVisibility();
    void syncNodes();
    void updateTweakReadout();
    bool headphonesMode() const { return modeBox.getSelectedItemIndex() == 1; }
    juce::RangedAudioParameter* trimParam (int band, const char* what) const { return proc.apvts.getParameter (RoomCorrectionProcessor::trimId (headphonesMode(), band, what)); }

    RoomCorrectionProcessor& proc;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    juce::TextButton enabledButton { "CORRECTION ON" };
    juce::ComboBox modeBox, profileBox, speakerTargetBox, headphoneTargetBox, phaseModeBox, lowLimitBox, sourceBox;
    juce::TextButton refreshButton { "Refresh" }, resetTweaksButton { "Reset tweaks" }, loadRewButton { "Load REW EQ..." };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ToggleButton levelMatchButton { "Level-matched A/B" };
    juce::Slider bass, tilt, phaseAmount, maxBoost, output;
    juce::Label bassL, tiltL, phaseL, boostL, outL, targetL, filterL, profileL, modeL, info, latencyL, tweakL, lowLimitL, sourceL;
    obp::ResponsePlot plot;

    std::unique_ptr<BA> enabledAtt, levelAtt;
    std::unique_ptr<CA> modeAtt, spkAtt, hpAtt, phaseModeAtt, lowLimitAtt, sourceAtt;
    std::unique_ptr<SA> bassAtt, tiltAtt, phaseAtt, boostAtt, outAtt;
    int lastLatency = -1;
    juce::String lastNodeState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomCorrectionEditor)
};
