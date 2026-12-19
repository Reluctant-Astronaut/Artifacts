#include "MainComponent.h"

namespace ra {

using namespace obp;

// ======================================================================= defaults per kind
std::vector<MicPosition> positionsFor (Kind k)
{
    const juce::String aim = " Every position is measured from position 1. Mic horizontal, pointing forward at the screen.";
    if (k == Kind::HiFi)
        return {
            { "1  Chair - head position", "Mic where your head is when you sit in the chair (between your ears)." + aim, 2.0 },
            { "2  Chair - 25 cm left", "Move the mic 25 cm to the left of position 1." + aim, 1.0 },
            { "3  Chair - 25 cm right", "25 cm to the right of position 1." + aim, 1.0 },
            { "4  80 cm back", "80 cm straight back from position 1, same height." + aim, 1.0 },
            { "5  80 cm back, 40 cm left", "80 cm back and 40 cm left of position 1." + aim, 1.0 },
            { "6  80 cm back, 40 cm right", "80 cm back and 40 cm right of position 1." + aim, 1.0 },
            { "7  160 cm back", "160 cm straight back from position 1." + aim, 1.0 },
            { "8  160 cm back, 40 cm left", "160 cm back and 40 cm left." + aim, 1.0 },
            { "9  160 cm back, 40 cm right", "160 cm back and 40 cm right." + aim, 1.0 },
            { "10  250 cm back", "250 cm back - where you listen further back in the room." + aim, 1.0 },
            { "11  250 cm back, 40 cm left", "250 cm back and 40 cm left." + aim, 1.0 },
            { "12  250 cm back, 40 cm right", "250 cm back and 40 cm right." + aim, 1.0 },
        };
    return {
        { "1  Listening position", "Mic exactly where the middle of your head is when you mix (between your ears)." + aim
                                   + " This position counts double and sets the time and level alignment.", 2.0 },
        { "2  15 cm left", "Move the mic 15 cm to the left of position 1, same height as position 1." + aim, 1.0 },
        { "3  15 cm right", "15 cm to the right of position 1, same height as position 1." + aim, 1.0 },
        { "4  15 cm forward", "15 cm towards the speakers from position 1, same height as position 1." + aim, 1.0 },
        { "5  15 cm back", "15 cm away from the speakers from position 1, same height as position 1." + aim, 1.0 },
        { "6  15 cm left, 15 cm back", "15 cm left and 15 cm back from position 1 - same height as position 1." + aim, 1.0 },
        { "7  15 cm right, 15 cm back", "15 cm right and 15 cm back from position 1 - same height as position 1." + aim, 1.0 },
        { "8  10 cm up", "Back to position 1, then raise the mic 10 cm (the only height changes are these last two)." + aim, 1.0 },
        { "9  10 cm down", "Position 1, lowered 10 cm (20 cm below position 8)." + aim, 1.0 },
    };
}

rc::RoomGeometry geometryFor (Kind k)
{
    if (k == Kind::HiFi)
    {
        auto r = rc::hifiGeometry();
        r.speakerSpacingM = 0; r.speakerToFrontWallM = 0; r.speakerToSideWallM = 0; // not measured for the Philips
        return r;
    }
    return {}; // studio KRK defaults (measured 2026-12-07)
}

// ======================================================================= construction
MainComponent::MainComponent()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Acoustics Measure"; o.filenameSuffix = ".settings";
    o.folderName = "Reluctant Astronaut/Acoustics"; o.osxLibrarySubFolder = "Application Support";
    props.setStorageParameters (o);
    auto* settings = props.getUserSettings();

    // ---------- audio device
    std::unique_ptr<juce::XmlElement> saved (settings->getXmlValue ("audioDevice"));
    juce::AudioDeviceManager::AudioDeviceSetup prefer;
    deviceManager.initialise (8, 8, saved.get(), true);
    if (! saved)
    {
        // First run: pick the SSL 18 if it is there.
        if (auto* type = deviceManager.getCurrentDeviceTypeObject())
        {
            const auto in = findDevice (type, true, { "SSL" }), out = findDevice (type, false, { "SSL" });
            if (in.isNotEmpty() && out.isNotEmpty())
            {
                auto s = deviceManager.getAudioDeviceSetup();
                s.inputDeviceName = in; s.outputDeviceName = out; s.sampleRate = 48000;
                deviceManager.setAudioDeviceSetup (s, true);
            }
        }
    }
    deviceManager.addChangeListener (this);
    deviceManager.addAudioCallback (&audio);
    deviceSelector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager, 1, 32, 2, 32, false, false, false, false);
    deviceSelector->addComponentListener (this);

    // ---------- tabs
    addAndMakeVisible (tabs);
    tabs.setComponentID ("tabs");
    tabs.setColour (juce::TabbedComponent::backgroundColourId, colours::background);
    tabs.addTab ("1  Setup", colours::panel, &setupPage, false);
    tabs.addTab ("2  Measure", colours::panel, &measurePage, false);
    tabs.addTab ("3  Results", colours::panel, &resultsPage, false);
    tabs.addTab ("4  Check", colours::panel, &checkPage, false);
    tabs.addTab ("Hi-Fi player", colours::panel, &hifiPage, false);

    auto label = [] (juce::Label& l, const juce::String& t, juce::Component& p, bool bright = false)
    {
        l.setText (t, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, bright ? colours::text : colours::dim);
        p.addAndMakeVisible (l);
    };

    // ---------- setup page
    setupPage.addAndMakeVisible (*deviceSelector);
    label (kindL, "What are you measuring?", setupPage);
    kindBox.addItemList ({ "Studio - KRK V4 (mixing position)", "Hi-Fi - Philips GL124 (listening area)", "Other speakers" }, 1);
    kindBox.setSelectedItemIndex (settings->getIntValue ("kind", 0), juce::dontSendNotification);
    kindBox.onChange = [this] { applyKindDefaults(); };
    setupPage.addAndMakeVisible (kindBox);
    label (nameL, "Profile name", setupPage);
    setupPage.addAndMakeVisible (nameEdit);
    label (outLL, "Left speaker output", setupPage);
    label (outRL, "Right speaker output", setupPage);
    label (micChL, "Mic input (48V on)", setupPage);
    for (auto* b : { &outLeftBox, &outRightBox, &micChannelBox }) setupPage.addAndMakeVisible (*b);
    micChannelBox.onChange = [this] { audio.setMeterChannel (micChannelBox.getSelectedItemIndex()); };
    label (micL, "Microphone", setupPage);
    micBox.addItem ("Behringer ECM8000 - no calibration file (flat)", 1);
    micBox.addItem ("Calibration file loaded", 2);
    micBox.setItemEnabled (2, false);
    micBox.setSelectedId (1, juce::dontSendNotification);
    micBox.onChange = [this] { if (micBox.getSelectedId() == 1) { micCal = {}; micName = "Behringer ECM8000 (no calibration file, treated as flat)"; } };
    setupPage.addAndMakeVisible (micBox);
    setupPage.addAndMakeVisible (loadCalButton);
    loadCalButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Mic calibration file (REW / miniDSP .txt or .cal)", juce::File(), "*.txt;*.cal;*.frd");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            auto cal = parseMicCalibration (f.loadFileAsString());
            if (cal.points.size() < 10) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Calibration", "Could not read that file."); return; }
            micCal = cal; micName = "Behringer ECM8000 + " + f.getFileName();
            micBox.changeItemText (2, "Calibration: " + f.getFileName());
            micBox.setItemEnabled (2, true);
            micBox.setSelectedId (2, juce::dontSendNotification);
        });
    };
    label (geomTitle, "Placement (cm, toe-in in degrees) - for the bass predictions and placement checks", setupPage, true);
    const char* geomNames[] = { "Tweeter spacing (centre to centre)", "Ear to tweeter", "Tweeter height", "Ear height",
                                "Front of speaker to wall behind it", "Speaker to side wall/shelf", "Ears to wall behind you", "Room width at the speakers",
                                "Toe-in (degrees inwards)" };
    double* geomTargets[] = { &geometry.speakerSpacingM, &geometry.listeningDistanceM, &geometry.tweeterHeightM, &geometry.earHeightM,
                              &geometry.speakerToFrontWallM, &geometry.speakerToSideWallM, &geometry.earToBackWallM, &geometry.widthM,
                              &geometry.toeInDeg };
    for (size_t i = 0; i < geom.size(); ++i)
    {
        label (geom[i].label, geomNames[i], setupPage);
        geom[i].target = geomTargets[i];
        geom[i].edit.setInputRestrictions (6, "0123456789.");
        geom[i].edit.onTextChange = [this, i]
        {
            readGeometry(); updateAdvice();
            // Remember what you type, per kind of profile, so it is there next time.
            props.getUserSettings()->setValue ("geom" + juce::String ((int) kind()) + "_" + juce::String ((int) i), geom[i].edit.getText());
        };
        setupPage.addAndMakeVisible (geom[i].edit);
    }
    adviceBox.setJustificationType (juce::Justification::topLeft);
    adviceBox.setColour (juce::Label::textColourId, colours::text);
    adviceBox.setColour (juce::Label::backgroundColourId, colours::panel);
    setupPage.addAndMakeVisible (adviceBox);

    // ---------- measure page
    label (stepInfo, "", measurePage, true);
    stepInfo.setJustificationType (juce::Justification::topLeft);

    label (levelInfo, "", measurePage, true);
    for (auto* b : { &noiseLeftButton, &noiseRightButton, &stopNoiseButton, &measureButton, &redoButton, &prevButton, &nextButton })
        measurePage.addAndMakeVisible (*b);
    noiseLeftButton.onClick = [this] { if (! busy) audio.startNoise (outLeftBox.getSelectedItemIndex(), micChannelBox.getSelectedItemIndex()); };
    noiseRightButton.onClick = [this] { if (! busy) audio.startNoise (outRightBox.getSelectedItemIndex(), micChannelBox.getSelectedItemIndex()); };
    stopNoiseButton.onClick = [this] { if (! busy) audio.stop(); };
    measureButton.setColour (juce::TextButton::buttonColourId, colours::corr.darker (0.5f));
    measureButton.onClick = [this] { startPositionMeasurement(); };
    redoButton.onClick = [this] { if (! busy && currentPos > 0) { selectPosition (currentPos - 1); startPositionMeasurement(); } };
    prevButton.onClick = [this] { if (! busy) selectPosition (currentPos - 1); };
    nextButton.onClick = [this] { if (! busy) selectPosition (currentPos + 1); };
    positionTitle.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
    label (positionTitle, "", measurePage, true);
    label (positionHowTo, "", measurePage, true);
    positionHowTo.setJustificationType (juce::Justification::topLeft);
    label (takeInfo, "", measurePage);
    takeInfo.setJustificationType (juce::Justification::topLeft);
    micMeter.getDb = [this] { return audio.getMode() == AudioEngine::Mode::HiFi ? -120.0f : audio.getMicPeakDb(); };
    measurePage.addAndMakeVisible (micMeter);
    hifiMeter.getDb = [this] { return isHiFiRunning() ? audio.getOutPeakDb() : -120.0f; };
    hifiMeter.greenLo = -40; hifiMeter.greenHi = -3;
    hifiPage.addAndMakeVisible (hifiMeter);
    listModel.owner = this;
    positionList.setModel (&listModel);
    positionList.setRowHeight (24);
    positionList.setColour (juce::ListBox::backgroundColourId, colours::panel);
    measurePage.addAndMakeVisible (positionList);

    // ---------- results page
    resultsPage.addAndMakeVisible (resultPlot);
    resultPlot.setRange (-24, 18);
    label (resultInfo, "No measurements yet. Measure all positions on the Measure page.", resultsPage, true);
    resultInfo.setJustificationType (juce::Justification::topLeft);
    resultsPage.addAndMakeVisible (saveButton);
    saveButton.setColour (juce::TextButton::buttonColourId, colours::corr.darker (0.5f));
    saveButton.onClick = [this] { saveProfile(); };
    resultsPage.addAndMakeVisible (showFolderButton);
    resultsPage.addAndMakeVisible (importRewButton);
    importRewButton.setTooltip ("Room EQ Wizard: File > Export > Export measurement as text. One file for both speakers, or one for left and one for right.");
    importRewButton.onClick = [this] { importRew(); };
    label (compareL, "Compare with", resultsPage);
    resultsPage.addAndMakeVisible (compareBox);
    compareBox.onChange = [this]
    {
        const int idx = compareBox.getSelectedId() - 2;
        compareFile = (idx >= 0 && idx < (int) history.size()) ? history[(size_t) idx].file : juce::File();
        if (shownProfile) showProfile (*shownProfile, shownFresh);
    };
    label (matchLabel, "", resultsPage, true);
    matchLabel.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    showFolderButton.onClick = [] { profilesDirectory().getParentDirectory().revealToUser(); };
    label (resultNameL, "Profile name", resultsPage);
    resultsPage.addAndMakeVisible (resultName);
    label (historyL, "Measurements and profiles (green = saved profile)", resultsPage);
    historyModel.owner = this;
    historyList.setModel (&historyModel);
    historyList.setRowHeight (38);
    historyList.setColour (juce::ListBox::backgroundColourId, colours::panel);
    resultsPage.addAndMakeVisible (historyList);

    // ---------- Check page
    label (checkInfo, "", checkPage, true);
    checkInfo.setJustificationType (juce::Justification::topLeft);
    checkInfo.setText ("Checks the correction in your real room: mic at position 1 (as on the Measure page), same outputs and level.\n"
                       "Plays 4 sweeps: left and right without correction, then left and right through the correction - with the settings below,\n"
                       "which should match the plugin. (Your tweak points in Cubase are not included.)", juce::dontSendNotification);
    label (checkProfileL, "Profile", checkPage);
    label (checkTargetL, "Target", checkPage);
    label (checkFilterL, "Filter", checkPage);
    label (checkLowL, "Down to", checkPage);
    label (checkPhaseL, "Bass phase", checkPage);
    label (checkStatus, "", checkPage, true);
    label (checkSummary, "", checkPage, true);
    checkSummary.setJustificationType (juce::Justification::topLeft);
    checkTargetBox.addItemList ({ "Flat", "House", "Harman (in-room)", "Translation", "Hi-Fi Warm" }, 1);
    checkTargetBox.setSelectedItemIndex (settings->getIntValue ("checkTarget", 2), juce::dontSendNotification);
    checkFilterBox.addItemList ({ "Linear phase (mixing)", "Low latency (tracking)" }, 1);
    checkFilterBox.setSelectedItemIndex (settings->getIntValue ("checkFilter", 0), juce::dontSendNotification);
    checkLowBox.addItemList (lowLimitNames(), 1);
    checkLowBox.setSelectedItemIndex (settings->getIntValue ("checkLow", 0), juce::dontSendNotification);
    checkPhaseBox.addItemList ({ "100 %", "50 %", "0 %" }, 1);
    checkPhaseBox.setSelectedItemIndex (settings->getIntValue ("checkPhase", 0), juce::dontSendNotification);
    for (auto* b : { &checkProfileBox, &checkTargetBox, &checkFilterBox, &checkLowBox, &checkPhaseBox }) checkPage.addAndMakeVisible (*b);
    checkPage.addAndMakeVisible (checkRunButton);
    checkRunButton.setColour (juce::TextButton::buttonColourId, colours::corr.darker (0.5f));
    checkRunButton.onClick = [this] { startCheck(); };
    checkPage.addAndMakeVisible (checkResponsePlot);
    checkPage.addAndMakeVisible (checkTimingPlot);
    checkResponsePlot.setRange (-18, 12);
    checkResponsePlot.setTitle ("Measured at position 1");
    checkTimingPlot.setRange (-10, 40);
    checkTimingPlot.setTitle ("Bass timing: delay vs the mids (ms)");

    // ---------- Hi-Fi page
    label (hifiInfo, "", hifiPage, true);
    hifiInfo.setJustificationType (juce::Justification::topLeft);
    hifiInfo.setText ("Plays your Mac's sound (Tidal, Spotify, YouTube...) through a room profile, outside Cubase.\n"
                      "In Tidal choose the output 'RA Acoustics Hi-Fi' (or set it as the Mac's sound output). This app picks it up,\n"
                      "corrects it and sends it to the speaker outputs below. The menu-bar icon switches Hi-Fi / Studio / Headphones / Bypass.",
                      juce::dontSendNotification);
    label (hifiOutL, "Speaker outputs (L / R)", hifiPage);
    label (hifiProfileL, "Room profile", hifiPage);
    label (hifiTargetL, "Target", hifiPage);
    label (hifiBassL, "Bass", hifiPage);
    label (hifiTiltL, "Tilt", hifiPage);
    label (hifiStatus, "", hifiPage, true);
    for (auto* b : { &hifiOutLeft, &hifiOutRight, &hifiProfileBox, &hifiTargetBox, &hifiModeBox }) hifiPage.addAndMakeVisible (*b);
    hifiModeBox.addItemList ({ "Hi-Fi - Philips profile", "Studio - KRK profile", "Headphones - NDH 30", "Bypass (no correction)" }, 1);
    hifiModeBox.setSelectedItemIndex (0, juce::dontSendNotification);
    hifiModeBox.onChange = [this] { setListenMode ((ListenMode) (hifiModeBox.getSelectedItemIndex() + 1)); };
    hifiTargetBox.addItemList ({ "Flat", "House", "Harman (in-room)", "Translation", "Hi-Fi Warm" }, 1);
    hifiTargetBox.setSelectedItemIndex (settings->getIntValue ("hifiTarget", 4), juce::dontSendNotification);
    for (auto* b : { &hifiTargetBox, &hifiProfileBox }) b->onChange = [this] { pushHiFiSettings(); };
    for (auto* s : { &hifiBass, &hifiTilt })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        s->onValueChange = [this] { pushHiFiSettings(); };
        hifiPage.addAndMakeVisible (*s);
    }
    hifiBass.setRange (-6, 6, 0.1); hifiBass.setTextValueSuffix (" dB"); hifiBass.setValue (settings->getDoubleValue ("hifiBass", 0), juce::dontSendNotification);
    hifiTilt.setRange (-1.5, 1.5, 0.05); hifiTilt.setTextValueSuffix (" dB/oct"); hifiTilt.setValue (settings->getDoubleValue ("hifiTilt", 0), juce::dontSendNotification);
    for (auto* b : { &hifiStart, &hifiCorrection }) hifiPage.addAndMakeVisible (*b);

    // Correction amount + tweak EQ (draggable points on the graph)
    label (hifiAmountL, "Correction amount", hifiPage);
    hifiAmount.setSliderStyle (juce::Slider::LinearHorizontal);
    hifiAmount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    hifiAmount.setRange (0, 100, 1); hifiAmount.setTextValueSuffix (" %");
    hifiAmount.setValue (settings->getDoubleValue ("hifiAmount", 100), juce::dontSendNotification);
    hifiAmount.onValueChange = [this] { pushHiFiSettings(); };
    hifiPage.addAndMakeVisible (hifiAmount);
    label (hifiVolumeL, "Volume", hifiPage);
    hifiVolume.setSliderStyle (juce::Slider::LinearHorizontal);
    hifiVolume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    hifiVolume.setRange (-12, 12, 0.5); hifiVolume.setTextValueSuffix (" dB");
    hifiVolume.setValue (settings->getDoubleValue ("hifiVolume", 0), juce::dontSendNotification);
    hifiVolume.setTooltip ("Makes up for the level the correction takes away (its headroom). Above 0 dB a peak guard rounds off "
                           "the loudest peaks just below full scale, so nothing clips.");
    hifiVolume.onValueChange = [this] { pushHiFiSettings(); };
    hifiPage.addAndMakeVisible (hifiVolume);
    label (hifiLowL, "Correct down to", hifiPage);
    hifiLowBox.addItemList (lowLimitNames(), 1);
    hifiLowBox.setSelectedItemIndex (settings->getIntValue ("hifiLowLimit", 0), juce::dontSendNotification);
    hifiLowBox.onChange = [this] { pushHiFiSettings(); };
    hifiPage.addAndMakeVisible (hifiLowBox);
    hifiPage.addAndMakeVisible (hifiPlot);
    hifiPlot.setRange (-18, 18);
    hifiPlot.setNodeLimits (6.0);
    label (hifiTweakL, "", hifiPage);
    hifiTweakL.setColour (juce::Label::textColourId, colours::tweaks);
    hifiPage.addAndMakeVisible (hifiResetTweaks);
    hifiResetTweaks.onClick = [this] { hifiTrim = defaultTrim(); saveHiFiTweaks(); pushHiFiSettings(); };
    hifiPlot.onNodeDragged = [this] (int b, double hz, double db) { hifiTrim[(size_t) b].hz = hz; hifiTrim[(size_t) b].gainDb = db; pushHiFiSettings(); };
    hifiPlot.onNodeWheel = [this] (int b, double d) { auto& q = hifiTrim[(size_t) b].q; q = juce::jlimit (0.3, 8.0, q * std::pow (2.0, d * 2.0)); saveHiFiTweaks(); pushHiFiSettings(); };
    hifiPlot.onNodeReset = [this] (int b) { hifiTrim[(size_t) b] = defaultTrim()[(size_t) b]; saveHiFiTweaks(); pushHiFiSettings(); };
    hifiPlot.onNodeSelected = [this] (int) { updateHiFiTweakReadout(); };
    hifiPlot.onNodeDragEnd = [this] (int) { saveHiFiTweaks(); };
    audio.hifi.onDesignChanged = [this] { refreshHiFiPlot(); };
    loadHiFiTweaks();
    refreshHiFiPlot();
    hifiStart.onClick = [this] { isHiFiRunning() ? stopHiFi() : startHiFi(); };
    hifiCorrection.setClickingTogglesState (true);
    hifiCorrection.setToggleState (true, juce::dontSendNotification);
    hifiCorrection.setColour (juce::TextButton::buttonOnColourId, colours::corr.darker (0.4f));
    hifiCorrection.onClick = [this]
    {
        hifiCorrection.setButtonText (hifiCorrection.getToggleState() ? "Correction ON" : "Bypassed");
        audio.hifi.setEnabled (hifiCorrection.getToggleState());
    };

    applyKindDefaults();
    refreshChannelBoxes();
    enableAllChannels();
    refreshHiFiProfiles();
    refreshHistory();
    if (! history.empty()) historyList.selectRow (0);
    refreshCheckProfiles();
    setSize (1100, 760);
    startTimerHz (20);
}

MainComponent::~MainComponent()
{
    stopTimer();
    audio.stop();
    if (auto* s = props.getUserSettings())
    {
        if (! isHiFiRunning()) if (auto xml = deviceManager.createStateXml()) s->setValue ("audioDevice", xml.get());
        s->setValue ("kind", kindBox.getSelectedItemIndex());
        s->setValue ("outLeft", outLeftBox.getSelectedItemIndex());
        s->setValue ("outRight", outRightBox.getSelectedItemIndex());
        s->setValue ("micChannel", micChannelBox.getSelectedItemIndex());
        s->setValue ("hifiTarget", hifiTargetBox.getSelectedItemIndex());
        s->setValue ("hifiBass", hifiBass.getValue());
        s->setValue ("hifiTilt", hifiTilt.getValue());
        s->setValue ("hifiAmount", hifiAmount.getValue());
        s->setValue ("checkTarget", checkTargetBox.getSelectedItemIndex());
        s->setValue ("checkFilter", checkFilterBox.getSelectedItemIndex());
        s->setValue ("checkLow", checkLowBox.getSelectedItemIndex());
        s->setValue ("checkPhase", checkPhaseBox.getSelectedItemIndex());
        s->setValue ("hifiLowLimit", hifiLowBox.getSelectedItemIndex());
        s->setValue ("hifiVolume", hifiVolume.getValue());
        saveHiFiTweaks();
        s->setValue ("hifiOutLeft", hifiOutLeft.getSelectedItemIndex());
        s->setValue ("hifiOutRight", hifiOutRight.getSelectedItemIndex());
        props.saveIfNeeded();
    }
    deviceSelector->removeComponentListener (this);
    deviceManager.removeAudioCallback (&audio);
    deviceManager.removeChangeListener (this);
    deviceManager.closeAudioDevice();
}

// ======================================================================= device handling
juce::String MainComponent::findDevice (juce::AudioIODeviceType* type, bool input, const juce::StringArray& keywords)
{
    type->scanForDevices();
    for (auto& n : type->getDeviceNames (input))
        for (auto& k : keywords) if (n.containsIgnoreCase (k)) return n;
    return {};
}

void MainComponent::enableAllChannels()
{
    // All channels on, so a channel number in the menus is the same as its index in the callback.
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr) return;
    auto s = deviceManager.getAudioDeviceSetup();
    const int ni = dev->getInputChannelNames().size(), no = dev->getOutputChannelNames().size();
    juce::BigInteger in, out; in.setRange (0, ni, true); out.setRange (0, no, true);
    if (s.inputChannels == in && s.outputChannels == out && ! s.useDefaultInputChannels && ! s.useDefaultOutputChannels) return;
    s.inputChannels = in; s.outputChannels = out; s.useDefaultInputChannels = s.useDefaultOutputChannels = false;
    forcingChannels = true;
    deviceManager.setAudioDeviceSetup (s, true);
    forcingChannels = false;
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (forcingChannels) return;
    enableAllChannels();
    refreshChannelBoxes();
}

void MainComponent::refreshChannelBoxes()
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    auto* s = props.getUserSettings();
    auto fill = [] (juce::ComboBox& b, const juce::StringArray& names, int wanted)
    {
        const int keep = b.getNumItems() > 0 ? b.getSelectedItemIndex() : wanted;
        b.clear (juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i) b.addItem (juce::String (i + 1) + ": " + names[i], i + 1);
        if (names.size() > 0) b.setSelectedItemIndex (juce::jlimit (0, names.size() - 1, keep), juce::dontSendNotification);
    };
    const auto outs = dev ? dev->getOutputChannelNames() : juce::StringArray();
    const auto ins = dev ? dev->getInputChannelNames() : juce::StringArray();
    if (! isHiFiRunning())
    {
        fill (outLeftBox, outs, s->getIntValue ("outLeft", 0));
        fill (outRightBox, outs, s->getIntValue ("outRight", 1));
        fill (micChannelBox, ins, s->getIntValue ("micChannel", 0));
        audio.setMeterChannel (micChannelBox.getSelectedItemIndex());
    }
    fill (hifiOutLeft, outs, s->getIntValue ("hifiOutLeft", 0));
    fill (hifiOutRight, outs, s->getIntValue ("hifiOutRight", 1));
}

// ======================================================================= setup page
void MainComponent::applyKindDefaults()
{
    const auto k = kind();
    geometry = geometryFor (k);
    for (size_t i = 0; i < geom.size(); ++i)
    {
        auto& g = geom[i];
        const auto key = "geom" + juce::String ((int) k) + "_" + juce::String ((int) i);
        const auto saved = props.getUserSettings()->getValue (key);
        const double scale = g.target == &geometry.toeInDeg ? 1.0 : 100.0;
        g.edit.setText (saved.isNotEmpty() ? saved : *g.target > 0 ? juce::String (juce::roundToInt (*g.target * scale)) : juce::String(),
                        juce::dontSendNotification);
    }
    readGeometry();
    const auto date = juce::Time::getCurrentTime().formatted ("%Y-%m-%d");
    nameEdit.setText ((k == Kind::Studio ? "KRK V4 studio " : k == Kind::HiFi ? "Philips GL124 hi-fi " : "Speakers ") + date, juce::dontSendNotification);
    stepInfo.setText (k == Kind::HiFi
        ? "Before you start (Philips):\n"
          "1. ECM8000 in an SSL 18 mic input, 48V ON. Mic on a stand.\n"
          "2. Only the Philips may play: the outputs chosen on the Setup page must reach Headphones B (line mode) and nothing else.\n"
          "    Mute the KRKs on the Monicon to be sure. Set the HP B knob and the amp volume to your normal listening level and mark both.\n"
          "3. Level check: play the test noise and set the SSL 18 input gain so the meter sits in the green zone."
        : "Before you start:\n"
          "1. ECM8000 in an SSL 18 mic input, 48V ON for that input. Mic on a stand.\n"
          "2. Monitor controller at your usual mixing level - mark that position on the knob. Philips silent.\n"
          "3. Quiet room: no fans, washing machine or traffic if you can.\n"
          "4. Level check: play the test noise and set the SSL 18 input gain so the meter sits in the green zone.",
        juce::dontSendNotification);
    positions = positionsFor (k);
    results.assign (positions.size(), {});
    builtProfile.reset();
    positionList.updateContent();
    selectPosition (0);
    updateAdvice();
    if (k == Kind::HiFi) hifiOutLeft.setTooltip ("Which SSL 18 outputs feed the Akai receiver");
}

void MainComponent::readGeometry()
{
    for (auto& g : geom) *g.target = g.edit.getText().getDoubleValue() / (g.target == &geometry.toeInDeg ? 1.0 : 100.0);
}

void MainComponent::updateAdvice()
{
    juce::String t;
    for (auto& a : rc::placementAdvice (geometry)) t << "- " << a << "\n";
    if (geometry.speakerSpacingM > 0 && geometry.listeningDistanceM > geometry.speakerSpacingM * 0.5)
    {
        const double half = geometry.speakerSpacingM * 0.5;
        const double ang = 2.0 * std::asin (half / geometry.listeningDistanceM) * 180.0 / rc::kPi;
        t << "- Angle between the speakers seen from your head: " << juce::String (juce::roundToInt (ang)) << " degrees (ideal about 60).\n";
    }
    t << "\nExpected bass features (the measurement should show these; most cancellation dips cannot be EQ'd away):\n";
    for (auto& p : rc::predictRoom (geometry))
        if (p.hz >= 30 && p.hz <= 300) t << "   " << juce::String (juce::roundToInt (p.hz)).paddedLeft (' ', 4) << " Hz   " << p.what << "\n";
    adviceBox.setText (t, juce::dontSendNotification);
}

// ======================================================================= measure page
int MainComponent::PositionListModel::getNumRows() { return (int) owner->positions.size(); }

void MainComponent::PositionListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) owner->positions.size()) return;
    if (selected) g.fillAll (colours::grid);
    const auto& r = owner->results[(size_t) row];
    g.setColour (! r.measured ? colours::dim : r.good ? colours::good : colours::warn);
    g.fillEllipse (8.0f, h * 0.5f - 5.0f, 10.0f, 10.0f);
    g.setColour (colours::text);
    g.drawText (owner->positions[(size_t) row].title, 26, 0, w - 30, h, juce::Justification::centredLeft);
}

void MainComponent::PositionListModel::selectedRowsChanged (int row)
{
    if (row >= 0 && ! owner->busy && row != owner->currentPos) owner->selectPosition (row);
}

void MainComponent::selectPosition (int i)
{
    if (positions.empty()) return;
    currentPos = juce::jlimit (0, (int) positions.size() - 1, i);
    positionList.selectRow (currentPos, true, true);
    positionTitle.setText ("Position " + positions[(size_t) currentPos].title, juce::dontSendNotification);
    positionHowTo.setText (positions[(size_t) currentPos].howTo + "\nThen sit still and quiet (or step out of the way) - each position plays a sweep from the left, then the right speaker.",
                           juce::dontSendNotification);
    takeInfo.setText (results[(size_t) currentPos].summary, juce::dontSendNotification);
}

void MainComponent::startPositionMeasurement()
{
    if (busy || isHiFiRunning()) return;
    if (deviceManager.getCurrentAudioDevice() == nullptr)
    { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "No audio device", "Choose the SSL 18 on the Setup page."); return; }
    audio.stop();
    sweep = rc::makeSweep (audio.getSampleRate(), 6.0, -12.0);
    busy = true;
    pendingLeftRecording.clear();
    startSweepFor (0);
}

void MainComponent::startSweepFor (int channel)
{
    sweepChannel = channel;
    audio.startSweep (sweep, channel == 0 ? outLeftBox.getSelectedItemIndex() : outRightBox.getSelectedItemIndex(),
                      micChannelBox.getSelectedItemIndex());
    takeInfo.setText (channel == 0 ? "Measuring LEFT speaker..." : "Measuring RIGHT speaker...", juce::dontSendNotification);
}

void MainComponent::sweepFinished (std::vector<float> rec)
{
    if (sweepChannel == 0)
    {
        pendingLeftRecording = std::move (rec);
        juce::Timer::callAfterDelay (400, [this] { startSweepFor (1); });
        return;
    }
    sweepChannel = -1;
    takeInfo.setText ("Analysing...", juce::dontSendNotification);
    const int pos = currentPos;
    const double fs = audio.getSampleRate();
    auto left = std::move (pendingLeftRecording);
    juce::Thread::launch ([this, pos, fs, left = std::move (left), right = std::move (rec), safe = juce::Component::SafePointer<MainComponent> (this)]() mutable
    {
        if (safe == nullptr) return;
        analyseTakes (pos, std::move (left), std::move (right), fs);
    });
}

void MainComponent::analyseTakes (int position, std::vector<float> left, std::vector<float> right, double fs)
{
    PositionResult r; r.measured = true; r.good = true;
    juce::String summary;
    const auto g = rc::makeGrid();
    const char* names[] = { "Left", "Right" };
    std::vector<float>* recs[] = { &left, &right };
    for (int c = 0; c < 2; ++c)
    {
        rc::Take t;
        t.ir = rc::deconvolve (*recs[c], sweep);
        t.info = rc::analyseImpulse (t.ir, *recs[c], fs);
        t.weight = positions[(size_t) position].weight;
        r.caps[(size_t) c] = rc::captureFromTake (t, fs, g);
        r.excessPhase[(size_t) c] = rc::lowFrequencyExcessPhase (t.ir, t.info.peakIndex, fs, g);
        r.arrivalMs[(size_t) c] = t.info.arrivalSamples / fs * 1000.0;
        float peak = 0; for (auto v : *recs[c]) peak = std::max (peak, std::abs (v));
        const double peakDb = juce::Decibels::gainToDecibels (peak, -120.0f);
        summary << names[c] << ": signal-to-noise " << juce::String (juce::roundToInt (t.info.peakToNoiseDb)) << " dB, mic peak "
                << juce::String (peakDb, 1) << " dBFS, arrival " << juce::String (r.arrivalMs[(size_t) c], 2) << " ms";
        if (t.info.clipped) { r.good = false; summary << "  - CLIPPED: lower the SSL input gain and redo"; }
        else if (peakDb < -45) { r.good = false; summary << "  - very quiet: raise the input gain (48V on?) and redo"; }
        else if (t.info.peakToNoiseDb < 40) { r.good = false; summary << "  - noisy: something loud in the room? Redo"; }
        summary << "\n";
    }
    if (std::abs (r.arrivalMs[0] - r.arrivalMs[1]) > 2.0 && position == 0)
        summary << "Left and right arrive " << juce::String (std::abs (r.arrivalMs[0] - r.arrivalMs[1]), 2)
                << " ms apart - check the mic is centred between the speakers.\n";
    r.summary = summary;
    juce::MessageManager::callAsync ([this, position, r = std::move (r), safe = juce::Component::SafePointer<MainComponent> (this)]() mutable
    {
        if (safe == nullptr) return;
        results[(size_t) position] = std::move (r);
        busy = false;
        positionList.repaint();
        takeInfo.setText (results[(size_t) position].summary, juce::dontSendNotification);
        const bool good = results[(size_t) position].good;
        const bool all = std::all_of (results.begin(), results.end(), [] (auto& x) { return x.measured; });
        if (all) { buildResults(); if (good) tabs.setCurrentTabIndex (2); }
        else if (good) selectPosition (position + 1);
    });
}

// ======================================================================= results + history
juce::File MainComponent::historyDirectory()
{
    auto d = profilesDirectory().getParentDirectory().getChildFile ("History");
    d.createDirectory();
    return d;
}

juce::var MainComponent::setupVar()
{
    auto* setup = new juce::DynamicObject();
    for (auto& g : geom) setup->setProperty (g.label.getText().removeCharacters (" ()/'"), g.edit.getText().getDoubleValue());
    setup->setProperty ("positions", (int) positions.size());
    return juce::var (setup);
}

void MainComponent::refreshHistory (const juce::File& select)
{
    history.clear();
    auto add = [this] (const juce::File& dir, bool saved)
    {
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.json"))
        {
            auto p = loadProfile (f);
            if (! p) continue;
            HistoryEntry e; e.file = f; e.saved = saved;
            e.title = saved ? f.getFileNameWithoutExtension() : juce::String (p->name);
            e.when = juce::String (p->created);
            history.push_back (e);
        }
    };
    add (profilesDirectory(), true);
    add (historyDirectory(), false);
    std::sort (history.begin(), history.end(), [] (auto& a, auto& b) { return a.when != b.when ? a.when > b.when : a.saved > b.saved; });
    historyList.updateContent();
    historyList.repaint();
    for (size_t i = 0; i < history.size(); ++i)
        if (select != juce::File() && history[i].file == select) historyList.selectRow ((int) i, false, true);
    refreshCompareBox();
}

void MainComponent::refreshCompareBox()
{
    compareBox.clear (juce::dontSendNotification);
    compareBox.addItem ("None", 1);
    int sel = 1;
    for (size_t i = 0; i < history.size(); ++i)
    {
        compareBox.addItem (history[i].title + "  (" + history[i].when + ")", (int) i + 2);
        if (history[i].file == compareFile) sel = (int) i + 2;
    }
    compareBox.setSelectedId (sel, juce::dontSendNotification);
}

void MainComponent::importRew()
{
    chooser = std::make_unique<juce::FileChooser> ("REW measurement export (.txt) - one file for both speakers, or left and right", juce::File(), "*.txt");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
    {
        auto files = fc.getResults();
        if (files.isEmpty()) return;
        juce::File l, r;
        for (auto& f : files)
        {
            const auto n = f.getFileNameWithoutExtension().toLowerCase();
            const bool right = n.contains ("right") || n.endsWith (" r") || n.endsWith ("_r") || n.endsWith ("-r");
            if (right && r == juce::File()) r = f; else if (l == juce::File()) l = f; else r = f;
        }
        if (r == juce::File()) r = l;
        auto rl = rc::parseRewResponse (l.loadFileAsString().toStdString()), rr = rc::parseRewResponse (r.loadFileAsString().toStdString());
        if (rl.hz.size() < 20 || rr.hz.size() < 20)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "REW import",
                "That doesn't look like a REW measurement export. In REW use File > Export > Export measurement as text.");
            return;
        }
        const auto name = "REW " + l.getFileNameWithoutExtension() + (r != l ? " + " + r.getFileNameWithoutExtension() : juce::String());
        auto p = rc::profileFromRew (name.toStdString(), rl, rr);
        p.created = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString();
        p.positions = 1;
        auto f = fileForNewProfile (name);
        f.replaceWithText (profileToJson (p));
        // Compare it straight away with the measurement that was on screen.
        const auto previouslyShown = historyList.getSelectedRow() >= 0 && historyList.getSelectedRow() < (int) history.size()
                                         ? history[(size_t) historyList.getSelectedRow()].file : juce::File();
        compareFile = f;
        refreshHiFiProfiles();
        refreshCheckProfiles();
        refreshHistory (previouslyShown);
        if (shownProfile) showProfile (*shownProfile, shownFresh);
    });
}

void MainComponent::HistoryModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) owner->history.size()) return;
    auto& e = owner->history[(size_t) row];
    if (selected) g.fillAll (colours::grid);
    g.setColour (e.saved ? colours::good : colours::dim);
    g.fillEllipse (8.0f, h * 0.5f - 4.0f, 8.0f, 8.0f);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (e.title, 24, 2, w - 28, h / 2, juce::Justification::centredLeft, true);
    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText (e.when + (e.saved ? "   saved profile" : "   measurement (not saved as profile)"), 24, h / 2, w - 28, h / 2 - 2, juce::Justification::centredLeft, true);
}

void MainComponent::HistoryModel::selectedRowsChanged (int row)
{
    if (row < 0 || row >= (int) owner->history.size()) return;
    if (auto p = loadProfile (owner->history[(size_t) row].file))
    {
        owner->builtProfile = *p;
        owner->resultName.setText (juce::String (p->name), juce::dontSendNotification);
        owner->showProfile (*p, false);
    }
}

void MainComponent::buildResults()
{
    std::vector<rc::ChannelTakes> chans (2);
    for (size_t p = 0; p < results.size(); ++p)
        for (size_t c = 0; c < 2; ++c)
        {
            if (! results[p].measured) return;
            chans[c].captures.push_back (results[p].caps[c]);
            if (p == 0) { chans[c].mainExcessPhase = results[p].excessPhase[c]; chans[c].mainArrivalMs = results[p].arrivalMs[c]; }
        }
    auto prof = rc::buildProfile (nameEdit.getText().toStdString(), chans, audio.getSampleRate(), micCal);
    prof.kind = kind() == Kind::HiFi ? "hifi" : "speakers";
    prof.created = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString();
    prof.mic = micName.toStdString();
    builtProfile = prof;
    resultName.setText (nameEdit.getText(), juce::dontSendNotification);

    // Keep it in History straight away, so closing the app never loses a measurement.
    auto f = historyDirectory().getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M ")
                                                         + juce::File::createLegalFileName (nameEdit.getText()), ".json", false);
    f.replaceWithText (profileToJson (prof, setupVar()));
    showProfile (prof, true);
    refreshHistory (f);
}

void MainComponent::showProfile (const rc::Profile& prof, bool fresh)
{
    shownProfile = prof; shownFresh = fresh;
    const auto& g = prof.grid;
    std::vector<ResponsePlot::Curve> curves;
    const double off = rc::bandMean (prof.channels[0].fineDb, g, 300, 3000);
    curves.push_back (ResponsePlot::fromGrid ("Left", colours::left, g, prof.channels[0].fineDb, -off));
    curves.push_back (ResponsePlot::fromGrid ("Right", colours::right, g, prof.channels[1].fineDb, -off));

    // Second measurement to compare (e.g. REW), dashed, with a match grade.
    matchLabel.setText ({}, juce::dontSendNotification);
    if (auto other = compareFile.existsAsFile() ? loadProfile (compareFile) : std::nullopt; other && other->grid.size() == g.size())
    {
        // Level-match the comparison to this measurement over 300 Hz - 3 kHz.
        for (size_t c = 0; c < 2; ++c)
        {
            const double o = rc::bandMean (other->channels[c].fineDb, g, 300, 3000) - rc::bandMean (prof.channels[c].fineDb, g, 300, 3000);
            auto k = ResponsePlot::fromGrid (c == 0 ? "Left (compare)" : "Right (compare)", (c == 0 ? colours::left : colours::right).brighter (0.5f),
                                             g, other->channels[c].fineDb, -off - o);
            k.dashed = true; k.thickness = 1.4f;
            curves.push_back (k);
        }
        const auto m = rc::compareProfiles (prof, *other);
        const juce::Colour gc[] = { colours::bad, colours::bad, colours::warn, colours::good, colours::good, colours::good };
        matchLabel.setColour (juce::Label::textColourId, gc[m.grade]);
        matchLabel.setText (juce::String (rc::matchGradeName (m.grade)).toUpperCase() + "  -  average difference " + juce::String (m.overall, 1)
                            + " dB  (bass " + juce::String (m.bass, 1) + ", mids " + juce::String (m.mids, 1) + ", treble " + juce::String (m.treble, 1) + " dB)",
                            juce::dontSendNotification);
        matchLabel.setTooltip ("Perfect < 0.75 dB, Great < 1.5, Good < 2.5, Moderate < 4, Poor < 6 dB average difference "
                               "(1/3-octave smoothed, levels matched at 300 Hz-3 kHz, 12 kHz and up left out because the mics differ most there).");
    }
    std::vector<ResponsePlot::Marker> marks;
    if (prof.kind != "hifi" || kind() == Kind::HiFi)
        for (auto& p : rc::predictRoom (geometry)) if (p.hz >= 30 && p.hz <= 300) marks.push_back ({ p.hz, p.what });
    resultPlot.setCurves (curves);
    resultPlot.setMarkers (marks);
    resultPlot.setTitle ("Measured in-room response (yellow lines = predicted bass features)");

    juce::String t;
    t << juce::String (prof.name) << "  -  measured " << juce::String (prof.created) << ", " << prof.positions << " positions, " << juce::String (prof.mic) << "\n";
    t << "Alignment: left " << juce::String (prof.channels[0].delayMs, 2) << " ms / " << juce::String (prof.channels[0].levelDb, 1) << " dB,  right "
      << juce::String (prof.channels[1].delayMs, 2) << " ms / " << juce::String (prof.channels[1].levelDb, 1) << " dB.   "
      << "Correction works down to about " << juce::String (juce::roundToInt (std::min (prof.channels[0].fLow, prof.channels[1].fLow))) << " Hz.\n";
    if (std::abs (prof.channels[0].levelDb - prof.channels[1].levelDb) > 3) t << "Left and right differ by more than 3 dB - check the speakers' own volume/trim settings.\n";
    if (fresh && ! std::all_of (results.begin(), results.end(), [] (auto& x) { return x.good; }))
        t << "Some positions had warnings (yellow on the Measure page). Consider redoing them before saving.\n";
    resultInfo.setText (t, juce::dontSendNotification);
}

void MainComponent::saveProfile()
{
    if (! builtProfile) { buildResults(); if (! builtProfile) return; }
    const auto name = resultName.getText().trim().isNotEmpty() ? resultName.getText().trim() : nameEdit.getText();
    builtProfile->name = name.toStdString();
    auto f = fileForNewProfile (name);
    if (f.replaceWithText (profileToJson (*builtProfile, setupVar())))
    {
        refreshHiFiProfiles();
        refreshCheckProfiles();
        refreshHistory (f);
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Saved",
            "Profile saved as \"" + f.getFileNameWithoutExtension() + "\".\nIn the plugin, press Refresh and choose it.");
    }
    else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Not saved", "Could not write " + f.getFullPathName());
}

// ======================================================================= Check
void MainComponent::refreshCheckProfiles()
{
    const auto keep = checkProfileBox.getText();
    checkProfileBox.clear (juce::dontSendNotification);
    juce::File newest; int newestIdx = -1, i = 0;
    for (auto& f : listProfiles())
    {
        checkProfileBox.addItem (f.getFileNameWithoutExtension(), ++i);
        if (newest == juce::File() || f.getLastModificationTime() > newest.getLastModificationTime()) { newest = f; newestIdx = i - 1; }
    }
    int sel = newestIdx;
    for (int k = 0; k < checkProfileBox.getNumItems(); ++k) if (checkProfileBox.getItemText (k) == keep) sel = k;
    if (sel >= 0) checkProfileBox.setSelectedItemIndex (sel, juce::dontSendNotification);
    checkProfileBox.setTextWhenNothingSelected ("No saved profiles yet");
}

void MainComponent::startCheck()
{
    if (busy || isHiFiRunning()) return;
    checkProfile = loadProfile (profilesDirectory().getChildFile (checkProfileBox.getText() + ".json"));
    if (! checkProfile) { checkStatus.setText ("Choose a saved profile first.", juce::dontSendNotification); return; }
    if (deviceManager.getCurrentAudioDevice() == nullptr) { checkStatus.setText ("Choose the SSL 18 on the Setup page.", juce::dontSendNotification); return; }
    audio.stop();
    const double fs = audio.getSampleRate();
    checkParams = {};
    checkParams.target = (rc::Target) juce::jmax (0, checkTargetBox.getSelectedItemIndex());
    checkParams.lowLimitHz = lowLimitHzFor (checkLowBox.getSelectedItemIndex());
    checkParams.phaseAmount = checkPhaseBox.getSelectedItemIndex() == 0 ? 1.0 : checkPhaseBox.getSelectedItemIndex() == 1 ? 0.5 : 0.0;
    checkFilters = rc::synthesise (rc::designSpeakers (*checkProfile, checkParams), fs,
                                   checkFilterBox.getSelectedItemIndex() == 1 ? rc::PhaseMode::LowLatency : rc::PhaseMode::Linear);
    checkSweep = rc::makeSweep (fs, 6.0, -12.0);
    busy = true;
    checkStep = 0;
    checkStatus.setColour (juce::Label::textColourId, colours::text);
    startCheckSweep();
}

void MainComponent::startCheckSweep()
{
    const int c = checkStep % 2;
    rc::Sweep s = checkSweep;
    if (checkStep >= 2) s.signal = rc::filterSweep (checkSweep, checkFilters.taps[(size_t) c]);
    audio.startSweep (s, c == 0 ? outLeftBox.getSelectedItemIndex() : outRightBox.getSelectedItemIndex(), micChannelBox.getSelectedItemIndex());
    const char* what[] = { "Sweep 1 of 4: left, without correction", "Sweep 2 of 4: right, without correction",
                           "Sweep 3 of 4: left, through the correction", "Sweep 4 of 4: right, through the correction" };
    checkStatus.setText (what[checkStep], juce::dontSendNotification);
}

void MainComponent::checkSweepFinished (std::vector<float> rec)
{
    checkRecs[(size_t) checkStep] = std::move (rec);
    if (++checkStep < 4) { juce::Timer::callAfterDelay (400, [this] { startCheckSweep(); }); return; }
    checkStep = -1;
    checkStatus.setText ("Analysing...", juce::dontSendNotification);
    const double fs = audio.getSampleRate();
    juce::Thread::launch ([this, recs = checkRecs, fs, safe = juce::Component::SafePointer<MainComponent> (this)]() mutable
    {
        if (safe != nullptr) analyseCheck (std::move (recs), fs);
    });
}

void MainComponent::analyseCheck (std::array<std::vector<float>, 4> recs, double fs)
{
    const auto g = rc::makeGrid();
    std::array<std::vector<double>, 4> ir, resp, gd;
    std::array<size_t, 4> pk {};
    std::array<double, 4> snr {};
    bool clipped = false;
    for (size_t i = 0; i < 4; ++i)
    {
        ir[i] = rc::deconvolve (recs[i], checkSweep);
        auto info = rc::analyseImpulse (ir[i], recs[i], fs);
        pk[i] = info.peakIndex; snr[i] = info.peakToNoiseDb; clipped = clipped || info.clipped;
        resp[i] = rc::smoothPowerToDb (rc::fdwResponsePower (ir[i], pk[i], fs, g, 15.0, true), g, rc::fineFraction);
        gd[i] = rc::groupDelayMs (ir[i], pk[i], fs, g);
    }
    std::vector<double> T (g.size());
    for (size_t i = 0; i < g.size(); ++i) T[i] = rc::targetDb (checkParams.target, g.f[i]) + rc::userCurveDb (checkParams, g.f[i]);
    const double fLow = checkParams.lowLimitHz > 0 ? checkParams.lowLimitHz
                                                   : std::min (checkProfile->channels[0].fLow, checkProfile->channels[1].fLow);
    auto dev = [&] (size_t i, double lo, double hi) { return rc::deviationFromTarget (resp[i], T, g, lo, hi); };
    const double bassB = 0.5 * (dev (0, fLow, 400) + dev (1, fLow, 400)), bassA = 0.5 * (dev (2, fLow, 400) + dev (3, fLow, 400));
    const double midB = 0.5 * (dev (0, 400, 10000) + dev (1, 400, 10000)), midA = 0.5 * (dev (2, 400, 10000) + dev (3, 400, 10000));
    const double phB = rc::medianAbs (rc::lrPhaseDifferenceDeg (ir[0], pk[0], ir[1], pk[1], fs, g), g, 40, 300);
    const double phA = rc::medianAbs (rc::lrPhaseDifferenceDeg (ir[2], pk[2], ir[3], pk[3], fs, g), g, 40, 300);
    std::vector<double> gdB (g.size()), gdA (g.size());
    for (size_t i = 0; i < g.size(); ++i) { gdB[i] = 0.5 * (gd[0][i] + gd[1][i]); gdA[i] = 0.5 * (gd[2][i] + gd[3][i]); }
    const double lo = std::max (40.0, fLow);
    const double spB = rc::spreadMs (gdB, g, lo, 300), spA = rc::spreadMs (gdA, g, lo, 300);
    const double prL = rc::preRingingDb (ir[2], pk[2], fs), prR = rc::preRingingDb (ir[3], pk[3], fs);

    juce::MessageManager::callAsync ([=, safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr) return;
        busy = false;
        std::vector<ResponsePlot::Curve> curves;
        const double toff = rc::bandMean (T, g, 300, 3000);
        const char* names[] = { "Before L", "Before R", "After L", "After R" };
        for (size_t i = 0; i < 4; ++i)
        {
            const double off = rc::bandMean (resp[i], g, 300, 3000);
            auto c = ResponsePlot::fromGrid (names[i], (i % 2 == 0 ? colours::left : colours::right).withAlpha (i < 2 ? 0.45f : 1.0f), g, resp[i], -off);
            c.thickness = i < 2 ? 1.1f : 2.2f;
            curves.push_back (c);
        }
        auto t = ResponsePlot::fromGrid ("Target", colours::target, g, T, -toff); t.dashed = true; curves.push_back (t);
        checkResponsePlot.setCurves (curves);
        auto timing = [&] (const juce::String& n, juce::Colour col, const std::vector<double>& v, float th)
        {
            ResponsePlot::Curve c; c.name = n; c.colour = col; c.thickness = th;
            for (size_t i = 0; i < g.size(); ++i) if (g.f[i] >= 20 && g.f[i] <= 1000) { c.freqs.push_back (g.f[i]); c.db.push_back (v[i]); }
            return c;
        };
        checkTimingPlot.setCurves ({ timing ("Before", colours::dim, gdB, 1.4f), timing ("After", colours::result, gdA, 2.2f) });

        auto verdict = [] (double b, double a) { return a < b * 0.9 ? "better" : a > b * 1.1 ? "WORSE" : "about the same"; };
        // Overall grade: bass counts double (it is what room correction is for).
        auto pts = [] (double b, double a, int w) { return a < b * 0.9 ? w : a > b * 1.1 ? -w : 0; };
        const double prMax = std::max (prL, prR);
        const int score = pts (bassB, bassA, 2) + pts (midB, midA, 1) + pts (phB, phA, 1) + pts (spB, spA, 1)
                        + (prMax < -40 ? 1 : prMax < -30 ? 0 : -2);
        const char* grade = score >= 5 ? "EXCELLENT" : score >= 3 ? "GREAT" : score >= 1 ? "GOOD" : score == 0 ? "MIXED" : "NOT HELPING - check the settings";
        const juce::Colour gradeCol = score >= 3 ? colours::good : score >= 1 ? colours::good.darker (0.2f) : score == 0 ? colours::warn : colours::bad;
        checkStatus.setColour (juce::Label::textColourId, gradeCol);
        juce::String sTxt;
        sTxt << "Bass (" << juce::roundToInt (fLow) << "-400 Hz) deviation from target: " << juce::String (bassB, 1) << " -> " << juce::String (bassA, 1) << " dB  (" << verdict (bassB, bassA) << ")\n"
             << "Mids and treble (400 Hz-10 kHz): " << juce::String (midB, 1) << " -> " << juce::String (midA, 1) << " dB  (" << verdict (midB, midA) << ")\n"
             << "Left/right phase match 40-300 Hz (median difference): " << juce::roundToInt (phB) << " -> " << juce::roundToInt (phA) << " degrees  (" << verdict (phB, phA) << ")\n"
             << "Bass timing spread " << juce::roundToInt (lo) << "-300 Hz: " << juce::String (spB, 1) << " -> " << juce::String (spA, 1) << " ms  (" << verdict (spB, spA) << ")\n"
             << "Pre-ringing (echo before the sound): left " << juce::roundToInt (prL) << " dB, right " << juce::roundToInt (prR) << " dB  ("
             << (std::max (prL, prR) < -40 ? "inaudible" : std::max (prL, prR) < -30 ? "low - compare with Low latency by ear" : "HIGH - try Low latency or less bass phase") << ")";
        if (clipped) sTxt << "\nWARNING: the mic clipped - lower the SSL input gain and run the check again.";
        else if (std::min ({ snr[0], snr[1], snr[2], snr[3] }) < 40) sTxt << "\nNote: noisy measurement (signal-to-noise below 40 dB) - the numbers are less reliable.";
        checkSummary.setText (sTxt, juce::dontSendNotification);
        checkStatus.setText ("Correction result: " + juce::String (grade) + "   (score " + juce::String (score) + " of 6)   -   "
                             + juce::Time::getCurrentTime().formatted ("%H:%M") + ", profile " + checkProfileBox.getText(), juce::dontSendNotification);
    });
}

// ======================================================================= Hi-Fi player
void MainComponent::refreshHiFiProfiles()
{
    const auto keep = hifiProfileBox.getText();
    hifiProfileBox.clear (juce::dontSendNotification);
    int i = 1;
    for (auto& f : listProfiles()) hifiProfileBox.addItem (f.getFileNameWithoutExtension(), i++);
    if (keep.isNotEmpty()) for (int k = 0; k < hifiProfileBox.getNumItems(); ++k) if (hifiProfileBox.getItemText (k) == keep) hifiProfileBox.setSelectedItemIndex (k, juce::dontSendNotification);
    hifiProfileBox.setTextWhenNothingSelected (hifiProfileBox.getNumItems() ? "Choose a profile" : "No profiles yet - measure first");
}

void MainComponent::pushHiFiSettings()
{
    EngineSettings s;
    s.headphones = listenMode == ListenMode::Headphones;
    s.speakerTarget = (rc::Target) juce::jmax (0, hifiTargetBox.getSelectedItemIndex());
    s.bassDb = hifiBass.getValue(); s.tiltDbPerOct = hifiTilt.getValue();
    s.phaseMode = rc::PhaseMode::Linear;
    s.trim = hifiTrim;
    s.amount = hifiAmount.getValue() / 100.0;
    s.lowLimitHz = lowLimitHzFor (hifiLowBox.getSelectedItemIndex());
    audio.hifi.setSettings (s);
    refreshHiFiPlot();
    audio.hifi.setEnabled (listenMode != ListenMode::Bypass && hifiCorrection.getToggleState());
    audio.hifi.setOutputGainDb ((float) hifiVolume.getValue());
    audio.setPeakGuard (hifiVolume.getValue() > 0.0);
    audio.hifi.setProfile (loadProfile (profilesDirectory().getChildFile (hifiProfileBox.getText() + ".json")));
}

void MainComponent::setListenMode (ListenMode m)
{
    listenMode = m;
    if (m == ListenMode::Off) { stopHiFi(); return; }
    hifiModeBox.setSelectedItemIndex ((int) m - 1, juce::dontSendNotification);
    // Pick the newest profile of the matching kind.
    if (m == ListenMode::HiFiPhilips || m == ListenMode::StudioKrk)
    {
        juce::File best;
        for (auto& f : listProfiles())
        {
            auto p = loadProfile (f);
            if (! p) continue;
            const bool isHiFi = p->kind == "hifi";
            if (isHiFi != (m == ListenMode::HiFiPhilips)) continue;
            if (best == juce::File() || f.getLastModificationTime() > best.getLastModificationTime()) best = f;
        }
        for (int k = 0; k < hifiProfileBox.getNumItems(); ++k)
            if (hifiProfileBox.getItemText (k) == best.getFileNameWithoutExtension()) hifiProfileBox.setSelectedItemIndex (k, juce::dontSendNotification);
        if (m == ListenMode::StudioKrk && hifiTargetBox.getSelectedItemIndex() == 4) hifiTargetBox.setSelectedItemIndex (2, juce::dontSendNotification);
        if (m == ListenMode::HiFiPhilips) hifiTargetBox.setSelectedItemIndex (props.getUserSettings()->getIntValue ("hifiTarget", 4), juce::dontSendNotification);
    }
    if (! isHiFiRunning()) startHiFi();
    pushHiFiSettings();
    if (onListenModeChanged) onListenModeChanged();
}

void MainComponent::startHiFi()
{
    if (isHiFiRunning()) return;
    audio.stop();
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (type == nullptr) return;
    const auto in = findDevice (type, true, { "RA Acoustics Hi-Fi", "BlackHole" });
    if (in.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Hi-Fi input missing",
            "The 'RA Acoustics Hi-Fi' sound device was not found. Run the installer again (it installs it).");
        listenMode = ListenMode::Off;
        return;
    }
    if (auto xml = deviceManager.createStateXml()) props.getUserSettings()->setValue ("audioDevice", xml.get());
    auto s = deviceManager.getAudioDeviceSetup();
    measurementOutputDevice = s.outputDeviceName;
    s.inputDeviceName = in;   // output stays on the SSL 18
    forcingChannels = true;
    const auto err = deviceManager.setAudioDeviceSetup (s, true);
    forcingChannels = false;
    enableAllChannels();
    if (err.isNotEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Hi-Fi", err); return; }
    if (listenMode == ListenMode::Off) listenMode = (ListenMode) (hifiModeBox.getSelectedItemIndex() + 1);
    pushHiFiSettings();
    audio.startHiFi (hifiOutLeft.getSelectedItemIndex(), hifiOutRight.getSelectedItemIndex());
    hifiStart.setButtonText ("Stop Hi-Fi");
    if (onListenModeChanged) onListenModeChanged();
}

void MainComponent::stopHiFi()
{
    if (! isHiFiRunning()) { listenMode = ListenMode::Off; return; }
    audio.stop();
    listenMode = ListenMode::Off;
    std::unique_ptr<juce::XmlElement> saved (props.getUserSettings()->getXmlValue ("audioDevice"));
    forcingChannels = true;
    deviceManager.initialise (8, 8, saved.get(), true);
    forcingChannels = false;
    enableAllChannels();
    refreshChannelBoxes();
    hifiStart.setButtonText ("Start Hi-Fi");
    if (onListenModeChanged) onListenModeChanged();
}

std::array<rc::TrimBand, 5> MainComponent::defaultTrim()
{
    return { rc::TrimBand { 60, 0, 1 }, { 200, 0, 1 }, { 1000, 0, 1 }, { 4000, 0, 1 }, { 10000, 0, 1 } };
}

void MainComponent::loadHiFiTweaks()
{
    hifiTrim = defaultTrim();
    auto parts = juce::StringArray::fromTokens (props.getUserSettings()->getValue ("hifiTrim"), ";", "");
    for (int i = 0; i < juce::jmin (5, parts.size()); ++i)
    {
        auto v = juce::StringArray::fromTokens (parts[i], ",", "");
        if (v.size() == 3) hifiTrim[(size_t) i] = { v[0].getDoubleValue(), v[1].getDoubleValue(), v[2].getDoubleValue() };
    }
}

void MainComponent::saveHiFiTweaks()
{
    juce::StringArray parts;
    for (auto& b : hifiTrim) parts.add (juce::String (b.hz, 1) + "," + juce::String (b.gainDb, 1) + "," + juce::String (b.q, 2));
    props.getUserSettings()->setValue ("hifiTrim", parts.joinIntoString (";"));
}

void MainComponent::updateHiFiTweakReadout()
{
    const int b = hifiPlot.getSelectedNode();
    if (b < 0) { hifiTweakL.setText ("Tweaks: drag a numbered point (left/right = frequency, up/down = gain, max 6 dB). Scroll on it = wider/narrower. Double-click = reset.", juce::dontSendNotification); return; }
    auto& t = hifiTrim[(size_t) b];
    hifiTweakL.setText ("Tweak " + juce::String (b + 1) + ":  " + (t.hz >= 1000 ? juce::String (t.hz / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (t.hz)) + " Hz")
                        + "   " + (t.gainDb > 0 ? "+" : "") + juce::String (t.gainDb, 1) + " dB   Q " + juce::String (t.q, 2), juce::dontSendNotification);
}

void MainComponent::refreshHiFiPlot()
{
    std::vector<ResponsePlot::Node> nodes;
    for (auto& t : hifiTrim) nodes.push_back ({ t.hz, t.gainDb, t.gainDb != 0.0 });
    hifiPlot.setNodes (nodes);
    updateHiFiTweakReadout();

    std::vector<ResponsePlot::Curve> curves;
    const auto g = rc::makeGrid();
    auto prof = audio.hifi.getProfile();
    auto corr = audio.hifi.getCorrection();
    const bool headphones = listenMode == ListenMode::Headphones;
    if (prof && ! headphones && prof->grid.size() == g.size())
    {
        std::vector<double> avg (g.size());
        for (size_t i = 0; i < g.size(); ++i) avg[i] = 0.5 * (prof->channels[0].fineDb[i] + prof->channels[1].fineDb[i]);
        const double off = rc::bandMean (avg, g, 300, 3000);
        auto m = ResponsePlot::fromGrid ("Measured", colours::left, g, avg, -off); m.thickness = 1.2f; curves.push_back (m);
        if (corr && corr->grid.size() == g.size())
        {
            auto c = ResponsePlot::fromGrid ("Correction", colours::correction, g, corr->channels[0].magDb); c.dashed = true; curves.push_back (c);
            std::vector<double> res (g.size());
            for (size_t i = 0; i < g.size(); ++i) res[i] = avg[i] - off + 0.5 * (corr->channels[0].magDb[i] + corr->channels[1].magDb[i]);
            auto r = ResponsePlot::fromGrid ("Result", colours::result, g, res); r.thickness = 2.4f; curves.push_back (r);
        }
    }
    else if (corr && corr->grid.size() == g.size())
    {
        auto c = ResponsePlot::fromGrid ("Correction", colours::correction, g, corr->channels[0].magDb); c.dashed = true; curves.push_back (c);
    }
    std::vector<double> t (g.size());
    bool any = false;
    std::vector<rc::TrimBand> bands (hifiTrim.begin(), hifiTrim.end());
    for (size_t i = 0; i < g.size(); ++i) { t[i] = rc::trimDb (bands, g.f[i]); any = any || t[i] != 0.0; }
    if (any) { auto c = ResponsePlot::fromGrid ("Your tweaks", colours::tweaks, g, t); c.thickness = 1.6f; curves.push_back (c); }
    hifiPlot.setCurves (std::move (curves));
}

// ======================================================================= timer / painting
void MainComponent::timerCallback()
{
    if (audio.isSweepDone())
    {
        if (checkStep >= 0) checkSweepFinished (audio.takeRecording());
        else sweepFinished (audio.takeRecording());
    }
    const auto mode = audio.getMode();
    meterDb = mode == AudioEngine::Mode::HiFi ? audio.getOutPeakDb() : audio.getMicPeakDb();
    if (mode == AudioEngine::Mode::Noise)
    {
        const float rms = audio.getMicRmsDb();
        juce::String t = "Mic level " + juce::String (rms, 1) + " dBFS RMS - ";
        t << (rms < -45 ? "too low: raise the SSL input gain (is 48V on?)" : rms < -35 ? "a little low: raise the gain"
              : rms > -15 ? "too hot: lower the input gain" : "good");
        levelInfo.setText (t, juce::dontSendNotification);
    }
    else if (mode == AudioEngine::Mode::Sweep) levelInfo.setText ("Sweep " + juce::String ((int) (audio.getProgress() * 100)) + "%", juce::dontSendNotification);
    else if (! busy) levelInfo.setText ("", juce::dontSendNotification);
    if (isHiFiRunning())
        hifiStatus.setText ("Playing: " + hifiModeBox.getText() + "   |   latency " + juce::String (juce::roundToInt (audio.hifi.getLatencySamples() / juce::jmax (1.0, audio.getSampleRate()) * 1000.0)) + " ms",
                            juce::dontSendNotification);
    else hifiStatus.setText ("Stopped", juce::dontSendNotification);
    measureButton.setEnabled (! busy && ! isHiFiRunning());
    checkRunButton.setEnabled (! busy && ! isHiFiRunning());
    redoButton.setEnabled (! busy && currentPos > 0);
    micMeter.repaint(); hifiMeter.repaint();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
}

void MainComponent::resized()
{
    const juce::ScopedValueSetter<bool> guard (inLayout, true);
    tabs.setBounds (getLocalBounds());
    // (the tab component insets its pages a little, so leave a margin at the bottom)
    auto page = tabs.getLocalBounds().withTrimmedTop (tabs.getTabBarDepth()).reduced (14).withTrimmedBottom (14);

    // setup
    {
        auto r = page;
        auto leftCol = r.removeFromLeft (440);
        const int selH = deviceSelector->getHeight() > 40 ? deviceSelector->getHeight() : 300;
        deviceSelector->setBounds (leftCol.getX(), leftCol.getY(), leftCol.getWidth(), selH);
        leftCol.removeFromTop (deviceSelector->getHeight()); // its own height after laying itself out
        leftCol.removeFromTop (8);
        auto row = [&] (juce::Label& l, juce::Component& c) { auto a = leftCol.removeFromTop (30); l.setBounds (a.removeFromLeft (150)); c.setBounds (a.reduced (2, 3)); };
        row (kindL, kindBox); row (nameL, nameEdit); row (outLL, outLeftBox); row (outRL, outRightBox); row (micChL, micChannelBox); row (micL, micBox);
        loadCalButton.setBounds (leftCol.removeFromTop (30).withTrimmedLeft (150).reduced (2, 3));
        r.removeFromLeft (16);
        geomTitle.setBounds (r.removeFromTop (24));
        for (auto& gf : geom) { auto a = r.removeFromTop (28); gf.label.setBounds (a.removeFromLeft (260)); gf.edit.setBounds (a.removeFromLeft (80).reduced (2, 2)); }
        r.removeFromTop (10);
        adviceBox.setBounds (r);
    }
    // measure
    {
        auto r = page;
        stepInfo.setBounds (r.removeFromTop (78));
        auto lv = r.removeFromTop (32);
        for (auto* b : { &noiseLeftButton, &noiseRightButton, &stopNoiseButton }) b->setBounds (lv.removeFromLeft (140).reduced (2));
        lv.removeFromLeft (10);
        micMeter.setBounds (lv.removeFromLeft (260).reduced (2, 6));
        levelInfo.setBounds (lv.withTrimmedLeft (8));
        r.removeFromTop (10);
        positionList.setBounds (r.removeFromLeft (260));
        r.removeFromLeft (16);
        positionTitle.setBounds (r.removeFromTop (32));
        positionHowTo.setBounds (r.removeFromTop (80));
        auto b = r.removeFromTop (40);
        prevButton.setBounds (b.removeFromLeft (40).reduced (2));
        measureButton.setBounds (b.removeFromLeft (240).reduced (2));
        nextButton.setBounds (b.removeFromLeft (40).reduced (2));
        b.removeFromLeft (10);
        redoButton.setBounds (b.removeFromLeft (140).reduced (2));
        r.removeFromTop (10);
        takeInfo.setBounds (r.removeFromTop (120));
    }
    // results
    {
        auto r = page;
        auto side = r.removeFromLeft (290);
        historyL.setBounds (side.removeFromTop (24));
        historyList.setBounds (side);
        r.removeFromLeft (14);
        auto top = r.removeFromTop (34);
        resultNameL.setBounds (top.removeFromLeft (90));
        resultName.setBounds (top.removeFromLeft (300).reduced (2, 4));
        top.removeFromLeft (8);
        saveButton.setBounds (top.removeFromLeft (150).reduced (2));
        showFolderButton.setBounds (top.removeFromLeft (150).reduced (2));
        auto top2 = r.removeFromTop (34);
        importRewButton.setBounds (top2.removeFromLeft (170).reduced (2));
        top2.removeFromLeft (10);
        compareL.setBounds (top2.removeFromLeft (92));
        compareBox.setBounds (top2.removeFromLeft (330).reduced (2, 4));
        r.removeFromTop (2);
        matchLabel.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        resultInfo.setBounds (r.removeFromBottom (64));
        resultPlot.setBounds (r.withTrimmedBottom (6));
    }
    // check
    {
        auto r = page;
        checkInfo.setBounds (r.removeFromTop (56));
        auto row = r.removeFromTop (32);
        auto put = [&] (juce::Label& l, juce::Component& c, int lw, int cw) { l.setBounds (row.removeFromLeft (lw)); c.setBounds (row.removeFromLeft (cw).reduced (2, 3)); row.removeFromLeft (8); };
        put (checkProfileL, checkProfileBox, 52, 200);
        put (checkTargetL, checkTargetBox, 48, 150);
        put (checkFilterL, checkFilterBox, 40, 170);
        put (checkLowL, checkLowBox, 56, 120);
        put (checkPhaseL, checkPhaseBox, 76, 80);
        auto row2 = r.removeFromTop (34);
        checkRunButton.setBounds (row2.removeFromLeft (220).reduced (2));
        checkStatus.setBounds (row2.withTrimmedLeft (10));
        checkSummary.setBounds (r.removeFromBottom (104));
        r.removeFromBottom (4);
        checkTimingPlot.setBounds (r.removeFromRight (r.getWidth() * 2 / 5));
        r.removeFromRight (8);
        checkResponsePlot.setBounds (r);
    }
    // hi-fi
    {
        auto r = page;
        hifiInfo.setBounds (r.removeFromTop (70));
        auto row = [&] (juce::Label* l, std::initializer_list<juce::Component*> cs)
        {
            auto a = r.removeFromTop (34);
            if (l) l->setBounds (a.removeFromLeft (180));
            for (auto* c : cs) c->setBounds (a.removeFromLeft (260).reduced (2, 4));
        };
        row (nullptr, { &hifiStart, &hifiCorrection });
        hifiModeBox.setBounds (r.removeFromTop (34).removeFromLeft (440).withTrimmedLeft (180).reduced (2, 4));
        row (&hifiOutL, { &hifiOutLeft, &hifiOutRight });
        row (&hifiProfileL, { &hifiProfileBox });
        row (&hifiTargetL, { &hifiTargetBox });
        row (&hifiBassL, { &hifiBass });
        row (&hifiTiltL, { &hifiTilt });
        row (&hifiAmountL, { &hifiAmount });
        row (&hifiLowL, { &hifiLowBox });
        row (&hifiVolumeL, { &hifiVolume });
        auto st = r.removeFromTop (28);
        hifiStatus.setBounds (st.removeFromLeft (560));
        hifiMeter.setBounds (st.removeFromLeft (300).reduced (2, 4));
        r.removeFromTop (4);
        auto tw = r.removeFromBottom (26);
        hifiResetTweaks.setBounds (tw.removeFromRight (120).reduced (0, 1));
        hifiTweakL.setBounds (tw);
        hifiPlot.setBounds (r.withTrimmedBottom (4));
    }
}

} // namespace ra
