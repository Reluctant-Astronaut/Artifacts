// Reluctant Astronaut Acoustics - Acoustics Measure: main window.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "AudioEngine.h"
#include <rc/verify.h>
#include <rc/rew.h>
#include "../../shared/ProfileIO.h"
#include "../../shared/ResponsePlot.h"

namespace ra {

// Kind of profile being measured. Each kind has its own default geometry, positions and target.
enum class Kind { Studio = 0, HiFi = 1, Other = 2 };

struct MicPosition { juce::String title, howTo; double weight = 1.0; };

std::vector<MicPosition> positionsFor (Kind k);
rc::RoomGeometry geometryFor (Kind k);

// Menu-bar switching for the Hi-Fi player.
enum class ListenMode { Off = 0, HiFiPhilips, StudioKrk, Headphones, Bypass };

// Horizontal level meter (dBFS) with a green zone.
struct LevelMeter : juce::Component
{
    std::function<float()> getDb;
    float greenLo = -35, greenHi = -15;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (obp::colours::panel); g.fillRoundedRectangle (r, 3);
        auto x = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
        g.setColour (obp::colours::good.withAlpha (0.18f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (greenLo), r.getY(), x (greenHi), r.getBottom()));
        const float db = getDb ? getDb() : -120.0f;
        g.setColour (db > -3 ? obp::colours::bad : db > greenHi ? obp::colours::warn : obp::colours::good);
        g.fillRoundedRectangle (r.withRight (x (db)).reduced (0, 3), 2);
        g.setColour (obp::colours::dim); g.setFont (juce::Font (juce::FontOptions (10.0f)));
        for (int d : { -60, -40, -20, 0 }) g.drawText (juce::String (d), (int) x ((float) d) - 12, (int) r.getY(), 24, (int) r.getHeight(), juce::Justification::centred);
    }
};

class MainComponent : public juce::Component, private juce::ChangeListener, private juce::Timer, private juce::ComponentListener
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    // Used by the menu-bar icon.
    void setListenMode (ListenMode m);
    ListenMode getListenMode() const { return listenMode; }
    bool isHiFiRunning() const { return audio.getMode() == AudioEngine::Mode::HiFi; }
    std::function<void()> onListenModeChanged;

private:
    // ---- pages
    struct Page : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (obp::colours::background); } };
    Page setupPage, measurePage, resultsPage, checkPage, hifiPage;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };

    // ---- audio
    juce::AudioDeviceManager deviceManager;
    AudioEngine audio;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> deviceSelector;
    juce::ApplicationProperties props;
    bool forcingChannels = false;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshChannelBoxes();
    void enableAllChannels();

    // ---- setup page
    juce::Label kindL, nameL, outLL, outRL, micChL, micL, geomTitle, adviceBox;
    juce::ComboBox kindBox, outLeftBox, outRightBox, micChannelBox, micBox;
    juce::TextEditor nameEdit;
    juce::TextButton loadCalButton { "Load calibration file..." };
    struct GeomField { juce::Label label; juce::TextEditor edit; double* target = nullptr; };
    std::array<GeomField, 9> geom;
    rc::RoomGeometry geometry;
    rc::MicCalibration micCal;
    juce::String micName = "Behringer ECM8000 (no calibration file, treated as flat)";
    std::unique_ptr<juce::FileChooser> chooser;
    void applyKindDefaults();
    void readGeometry();
    void updateAdvice();

    // ---- measure page
    juce::Label stepInfo, levelInfo, positionTitle, positionHowTo, takeInfo;
    juce::TextButton noiseLeftButton { "Test noise LEFT" }, noiseRightButton { "Test noise RIGHT" }, stopNoiseButton { "Stop noise" };
    juce::TextButton measureButton { "Measure this position" }, redoButton { "Redo previous" }, prevButton { "<" }, nextButton { ">" };
    juce::ListBox positionList;
    struct PositionListModel : juce::ListBoxModel
    {
        MainComponent* owner = nullptr;
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override;
    } listModel;
    struct PositionResult
    {
        bool measured = false, good = false;
        juce::String summary;
        std::array<rc::PositionCapture, 2> caps;
        std::array<std::vector<double>, 2> excessPhase;
        std::array<double, 2> arrivalMs {};
    };
    std::vector<MicPosition> positions;
    std::vector<PositionResult> results;
    int currentPos = 0, sweepChannel = -1;
    bool busy = false;
    rc::Sweep sweep;
    std::vector<float> pendingLeftRecording;
    void selectPosition (int i);
    void startPositionMeasurement();
    void startSweepFor (int channel);
    void sweepFinished (std::vector<float> rec);
    void analyseTakes (int position, std::vector<float> left, std::vector<float> right, double fs);
    float meterDb = -120;
    LevelMeter micMeter, hifiMeter;

    // ---- results page
    obp::ResponsePlot resultPlot;
    juce::Label resultInfo, historyL, resultNameL;
    juce::TextEditor resultName;
    juce::TextButton saveButton { "Save profile" }, showFolderButton { "Show in Finder" }, importRewButton { "Import from REW..." };
    juce::Label compareL, matchLabel;
    juce::ComboBox compareBox;            // a second measurement to overlay and grade against
    juce::File compareFile;
    std::optional<rc::Profile> shownProfile;
    bool shownFresh = false;
    void importRew();
    void refreshCompareBox();
    std::optional<rc::Profile> builtProfile;
    juce::var builtSetup;
    // Every finished measurement is kept in History automatically (even if never saved as a
    // profile); saved profiles live in Profiles. Both are listed on the Results page.
    struct HistoryEntry { juce::File file; bool saved = false; juce::String title, when; };
    std::vector<HistoryEntry> history;
    juce::ListBox historyList;
    struct HistoryModel : juce::ListBoxModel
    {
        MainComponent* owner = nullptr;
        int getNumRows() override { return (int) owner->history.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override;
    } historyModel;
    static juce::File historyDirectory();
    void refreshHistory (const juce::File& select = {});
    void showProfile (const rc::Profile&, bool freshMeasurement);
    juce::var setupVar();
    void buildResults();
    void saveProfile();

    // ---- Check page: sweeps without and with the correction, at the listening position
    juce::Label checkInfo, checkProfileL, checkTargetL, checkFilterL, checkLowL, checkPhaseL, checkStatus, checkSummary;
    juce::ComboBox checkProfileBox, checkTargetBox, checkFilterBox, checkLowBox, checkPhaseBox;
    juce::TextButton checkRunButton { "Run check (4 sweeps)" };
    obp::ResponsePlot checkResponsePlot, checkTimingPlot;
    int checkStep = -1;                       // -1 idle, 0..3 = before L, before R, after L, after R
    std::array<std::vector<float>, 4> checkRecs;
    std::optional<rc::Profile> checkProfile;
    rc::DesignParams checkParams;
    rc::FilterSet checkFilters;
    rc::Sweep checkSweep;
    void refreshCheckProfiles();
    void startCheck();
    void startCheckSweep();
    void checkSweepFinished (std::vector<float> rec);
    void analyseCheck (std::array<std::vector<float>, 4> recs, double fs);

    // ---- Hi-Fi page
    juce::Label hifiInfo, hifiOutL, hifiProfileL, hifiTargetL, hifiStatus, hifiBassL, hifiTiltL;
    juce::ComboBox hifiOutLeft, hifiOutRight, hifiProfileBox, hifiTargetBox, hifiModeBox;
    juce::Slider hifiBass, hifiTilt, hifiAmount, hifiVolume;
    juce::Label hifiAmountL, hifiTweakL, hifiLowL, hifiVolumeL;
    juce::ComboBox hifiLowBox;
    juce::TextButton hifiResetTweaks { "Reset tweaks" };
    obp::ResponsePlot hifiPlot;
    std::array<rc::TrimBand, 5> hifiTrim;
    static std::array<rc::TrimBand, 5> defaultTrim();
    void loadHiFiTweaks();
    void saveHiFiTweaks();
    void refreshHiFiPlot();
    void updateHiFiTweakReadout();
    juce::TextButton hifiStart { "Start Hi-Fi" }, hifiCorrection { "Correction ON" };
    ListenMode listenMode = ListenMode::Off;
    juce::String measurementOutputDevice;
    void startHiFi();
    void stopHiFi();
    void pushHiFiSettings();
    void refreshHiFiProfiles();
    static juce::String findDevice (juce::AudioIODeviceType*, bool input, const juce::StringArray& keywords);

    void timerCallback() override;
    // The device panel sets its own height (it grows when the Mac shows separate input/output
    // devices, sample rate and buffer size), so the controls below it move down with it.
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override { if (wasResized && ! inLayout) resized(); }
    bool inLayout = false;
    Kind kind() const { return (Kind) juce::jmax (0, kindBox.getSelectedItemIndex()); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace ra
