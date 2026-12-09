#include "PluginEditor.h"

using namespace obp;

static void styleSlider (juce::Slider& s, juce::Label& l, const juce::String& name, juce::Component& parent)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    s.setColour (juce::Slider::rotarySliderFillColourId, colours::corr);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    l.setText (name, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setColour (juce::Label::textColourId, colours::dim);
    parent.addAndMakeVisible (s); parent.addAndMakeVisible (l);
}

static void styleLabel (juce::Label& l, const juce::String& t, juce::Component& parent)
{
    l.setText (t, juce::dontSendNotification);
    l.setColour (juce::Label::textColourId, colours::dim);
    parent.addAndMakeVisible (l);
}

RoomCorrectionEditor::RoomCorrectionEditor (RoomCorrectionProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    auto& s = proc.apvts;
    enabledButton.setClickingTogglesState (true);
    enabledButton.setColour (juce::TextButton::buttonOnColourId, colours::corr.darker (0.4f));
    enabledButton.onStateChange = [this] { enabledButton.setButtonText (enabledButton.getToggleState() ? "CORRECTION ON" : "BYPASSED"); };
    addAndMakeVisible (enabledButton);
    enabledAtt = std::make_unique<BA> (s, "enabled", enabledButton);

    modeBox.addItemList ({ "Speakers", "Headphones (NDH 30)" }, 1);
    addAndMakeVisible (modeBox); modeAtt = std::make_unique<CA> (s, "mode", modeBox);
    modeBox.onChange = [this] { updateVisibility(); };

    speakerTargetBox.addItemList (RoomCorrectionProcessor::speakerTargetNames, 1);
    headphoneTargetBox.addItemList (RoomCorrectionProcessor::headphoneTargetNames, 1);
    phaseModeBox.addItemList (RoomCorrectionProcessor::phaseModeNames, 1);
    addAndMakeVisible (speakerTargetBox); addAndMakeVisible (headphoneTargetBox); addAndMakeVisible (phaseModeBox);
    spkAtt = std::make_unique<CA> (s, "speakerTarget", speakerTargetBox);
    hpAtt = std::make_unique<CA> (s, "headphoneTarget", headphoneTargetBox);
    phaseModeAtt = std::make_unique<CA> (s, "phaseMode", phaseModeBox);
    sourceBox.addItemList ({ "Our correction", "REW EQ file" }, 1);
    addAndMakeVisible (sourceBox);
    sourceAtt = std::make_unique<CA> (s, "source", sourceBox);
    sourceBox.setTooltip ("Second opinion: use an EQ designed in Room EQ Wizard (export its filter settings as text) instead of our correction.");
    addAndMakeVisible (loadRewButton);
    loadRewButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("REW filter settings (.txt) - one file for both speakers, or one for left and one for right", juce::File(), "*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResults().isEmpty()) return;
            proc.loadRewEq (fc.getResults());
            if (auto* p = proc.apvts.getParameter ("source")) p->setValueNotifyingHost (1.0f);
        });
    };
    lowLimitBox.addItemList (obp::lowLimitNames(), 1);
    addAndMakeVisible (lowLimitBox);
    lowLimitAtt = std::make_unique<CA> (s, "lowLimit", lowLimitBox);
    lowLimitBox.setTooltip ("How low the room correction works. Auto stops where the measurement shows the speakers fall away. "
                            "Lower settings let the correction lift the deep bass, limited by Max boost.");

    addAndMakeVisible (profileBox);
    profileBox.onChange = [this] { if (profileBox.getSelectedId() > 0) proc.selectProfile (profileBox.getText()); };
    addAndMakeVisible (refreshButton);
    refreshButton.onClick = [this] { proc.refreshProfiles(); refreshProfileBox(); };

    levelMatchButton.setColour (juce::ToggleButton::textColourId, colours::text);
    addAndMakeVisible (levelMatchButton); levelAtt = std::make_unique<BA> (s, "levelMatch", levelMatchButton);

    styleSlider (bass, bassL, "Bass", *this);          bassAtt = std::make_unique<SA> (s, "bass", bass);
    styleSlider (tilt, tiltL, "Tilt", *this);          tiltAtt = std::make_unique<SA> (s, "tilt", tilt);
    styleSlider (phaseAmount, phaseL, "Bass phase", *this); phaseAtt = std::make_unique<SA> (s, "phaseAmount", phaseAmount);
    styleSlider (maxBoost, boostL, "Max boost", *this); boostAtt = std::make_unique<SA> (s, "maxBoost", maxBoost);
    styleSlider (output, outL, "Output", *this);       outAtt = std::make_unique<SA> (s, "output", output);

    styleLabel (modeL, "Listening on", *this);
    styleLabel (profileL, "Room profile", *this);
    styleLabel (targetL, "Target", *this);
    styleLabel (filterL, "Filter", *this);
    styleLabel (lowLimitL, "Down to", *this);
    styleLabel (sourceL, "Source", *this);
    styleLabel (latencyL, "", *this);
    info.setColour (juce::Label::textColourId, colours::dim);
    info.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (info);
    addAndMakeVisible (plot);

    // Tweaks: five draggable EQ points on the graph, laid on top of the suggested correction.
    tweakL.setColour (juce::Label::textColourId, colours::tweaks);
    plot.setHiddenCurves (proc.hiddenCurves);
    plot.onVisibilityChanged = [this] { proc.hiddenCurves = plot.getHiddenCurves(); };
    tweakL.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (tweakL);
    addAndMakeVisible (resetTweaksButton);
    resetTweaksButton.onClick = [this] { proc.resetTrim (headphonesMode()); syncNodes(); refreshPlot(); };
    plot.setNodeLimits (6.0);
    plot.onNodeDragStart = [this] (int b) { for (auto* w : { "Freq", "Gain" }) trimParam (b, w)->beginChangeGesture(); };
    plot.onNodeDragEnd = [this] (int b) { for (auto* w : { "Freq", "Gain" }) trimParam (b, w)->endChangeGesture(); };
    plot.onNodeDragged = [this] (int b, double hz, double db)
    {
        auto* f = trimParam (b, "Freq"); auto* g = trimParam (b, "Gain");
        f->setValueNotifyingHost (f->convertTo0to1 ((float) hz));
        g->setValueNotifyingHost (g->convertTo0to1 ((float) db));
        updateTweakReadout(); refreshPlot();
    };
    plot.onNodeWheel = [this] (int b, double delta)
    {
        auto* q = trimParam (b, "Q");
        q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, q->getValue() + (float) delta * 0.25f));
        updateTweakReadout(); refreshPlot();
    };
    plot.onNodeReset = [this] (int b)
    {
        for (auto* w : { "Freq", "Gain", "Q" }) { auto* p = trimParam (b, w); p->setValueNotifyingHost (p->getDefaultValue()); }
        syncNodes(); refreshPlot();
    };
    plot.onNodeSelected = [this] (int) { updateTweakReadout(); };
    syncNodes();

    proc.engine.onDesignChanged = [this] { refreshPlot(); };
    refreshProfileBox();
    updateVisibility();
    refreshPlot();
    setResizable (true, true);
    setResizeLimits (820, 520, 1600, 1000);
    setSize (940, 712);
    startTimerHz (15);
}

RoomCorrectionEditor::~RoomCorrectionEditor() { proc.engine.onDesignChanged = nullptr; }

void RoomCorrectionEditor::refreshProfileBox()
{
    profileBox.clear (juce::dontSendNotification);
    auto names = proc.getProfileNames();
    profileBox.addItemList (names, 1);
    const int idx = names.indexOf (proc.getCurrentProfileName());
    if (idx >= 0) profileBox.setSelectedItemIndex (idx, juce::dontSendNotification);
    profileBox.setTextWhenNothingSelected (names.isEmpty() ? "No profiles yet - measure with Acoustics Measure" : "Choose a profile");
}

void RoomCorrectionEditor::updateVisibility()
{
    const bool hp = modeBox.getSelectedItemIndex() == 1;
    speakerTargetBox.setVisible (! hp); headphoneTargetBox.setVisible (hp);
    profileBox.setEnabled (! hp); refreshButton.setEnabled (! hp);
    phaseAmount.setEnabled (! hp);
    lowLimitBox.setEnabled (! hp);
    sourceBox.setEnabled (! hp); loadRewButton.setEnabled (! hp);
    syncNodes();
}

void RoomCorrectionEditor::syncNodes()
{
    std::vector<ResponsePlot::Node> nodes;
    juce::String state;
    for (int b = 0; b < RoomCorrectionProcessor::numTrimBands; ++b)
    {
        auto* f = trimParam (b, "Freq"); auto* g = trimParam (b, "Gain"); auto* q = trimParam (b, "Q");
        const double hz = f->convertFrom0to1 (f->getValue()), db = g->convertFrom0to1 (g->getValue());
        nodes.push_back ({ hz, db, db != 0.0 });
        state << hz << "," << db << "," << q->getValue() << (headphonesMode() ? "h;" : "s;");
    }
    if (state == lastNodeState) return;   // also catches host automation and preset recall
    const bool first = lastNodeState.isEmpty();
    lastNodeState = state;
    plot.setNodes (std::move (nodes));
    updateTweakReadout();
    if (! first) refreshPlot();
}

void RoomCorrectionEditor::updateTweakReadout()
{
    const int b = plot.getSelectedNode();
    if (b < 0) { tweakL.setText ("Tweaks: drag a numbered point (left/right = frequency, up/down = gain, max 6 dB). Scroll on it = wider/narrower. Double-click = reset.", juce::dontSendNotification); return; }
    auto* f = trimParam (b, "Freq"); auto* g = trimParam (b, "Gain"); auto* q = trimParam (b, "Q");
    const double hz = f->convertFrom0to1 (f->getValue()), db = g->convertFrom0to1 (g->getValue()), qq = q->convertFrom0to1 (q->getValue());
    tweakL.setText ("Tweak " + juce::String (b + 1) + ":  " + (hz >= 1000 ? juce::String (hz / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz")
                    + "   " + (db > 0 ? "+" : "") + juce::String (db, 1) + " dB   Q " + juce::String (qq, 2)
                    + "     (scroll = width, double-click = reset)", juce::dontSendNotification);
}

void RoomCorrectionEditor::timerCallback()
{
    syncNodes();
    const int lat = proc.getLatencySamples();
    if (lat != lastLatency)
    {
        lastLatency = lat;
        const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        latencyL.setText ("Latency " + juce::String (lat) + " samples (" + juce::String (lat / sr * 1000.0, 1) + " ms)", juce::dontSendNotification);
    }
}

void RoomCorrectionEditor::refreshPlot()
{
    auto corr = proc.engine.getCorrection();
    auto prof = proc.engine.getProfile();
    auto s = proc.engine.getSettings();
    std::vector<ResponsePlot::Curve> curves;
    juce::String text;

    if (s.headphones)
    {
        auto g = rc::makeGrid();
        std::vector<double> raw (g.size()), tgt (g.size());
        for (size_t i = 0; i < g.size(); ++i)
        {
            const double f = std::clamp (g.f[i], 20.0, 20000.0);
            raw[i] = rc::headphoneCurve (rc::hp::kNdh30Db, f);
            tgt[i] = rc::targetDb (s.headphoneTarget, f) + rc::lowShelfDb (f, 105, s.bassDb) + rc::tiltDb (f, s.tiltDbPerOct);
        }
        const double off = rc::bandMean (raw, g, 300, 3000), toff = rc::bandMean (tgt, g, 300, 3000);
        curves.push_back (ResponsePlot::fromGrid ("NDH 30 (oratory1990)", colours::left, g, raw, -off));
        auto t = ResponsePlot::fromGrid ("Target", colours::target, g, tgt, -toff); t.dashed = true; curves.push_back (t);
        if (corr)
        {
            auto c = ResponsePlot::fromGrid ("Correction", colours::correction, corr->grid, corr->channels[0].magDb); c.thickness = 1.6f; c.dashed = true; curves.push_back (c);
            std::vector<double> res (g.size()); for (size_t i = 0; i < g.size(); ++i) res[i] = raw[i] - off + corr->channels[0].magDb[i];
            auto r = ResponsePlot::fromGrid ("Result", colours::result, g, res); r.thickness = 2.4f; curves.push_back (r);
        }
        text = "Headphone correction from the published NDH 30 measurement by oratory1990 (via AutoEq). "
               "Same curve for both ears; no room profile involved.";
        plot.setMarkers ({});
    }
    else if (prof)
    {
        const auto& g = prof->grid;
        std::vector<double> tgt (g.size());
        for (size_t i = 0; i < g.size(); ++i) tgt[i] = rc::targetDb (s.speakerTarget, g.f[i]) + rc::lowShelfDb (g.f[i], 105, s.bassDb) + rc::tiltDb (g.f[i], s.tiltDbPerOct);
        const double toff = rc::bandMean (tgt, g, 300, 3000);
        const juce::Colour cols[] = { colours::left, colours::right };
        const char* names[] = { "Left", "Right" };
        std::vector<double> avgRes (g.size(), 0.0);
        for (size_t c = 0; c < 2; ++c)
        {
            auto& ch = prof->channels[c];
            const double off = rc::bandMean (ch.fineDb, g, 300, 3000);
            auto m = ResponsePlot::fromGrid (names[c], cols[c].withAlpha (0.8f), g, ch.fineDb, -off); m.thickness = 1.2f; curves.push_back (m);
            if (corr) for (size_t i = 0; i < g.size(); ++i) avgRes[i] += 0.5 * (ch.fineDb[i] - off + corr->channels[c].magDb[i]);
        }
        auto t = ResponsePlot::fromGrid ("Target", colours::target, g, tgt, -toff); t.dashed = true; curves.push_back (t);
        if (corr)
        {
            auto c = ResponsePlot::fromGrid ("Correction", colours::correction, g, corr->channels[0].magDb); c.thickness = 1.6f; c.dashed = true; curves.push_back (c);
            auto r = ResponsePlot::fromGrid ("Result", colours::result, g, avgRes); r.thickness = 2.4f; curves.push_back (r);
        }
        text << juce::String (prof->name) << "  |  " << prof->positions << " positions, " << juce::String (prof->created)
             << "\nL: " << juce::String (prof->channels[0].delayMs, 2) << " ms, " << juce::String (prof->channels[0].levelDb, 1) << " dB   "
             << "R: " << juce::String (prof->channels[1].delayMs, 2) << " ms, " << juce::String (prof->channels[1].levelDb, 1) << " dB   "
             << "Correction works down to " << (s.lowLimitHz > 0 ? juce::String (juce::roundToInt (s.lowLimitHz)) + " Hz (your setting)"
                                                                    : juce::String (juce::roundToInt (prof->channels[0].fLow)) + " Hz (auto, from the measurement)");
        plot.setMarkers ({});
    }
    else
    {
        text = "No room profile loaded. Measure your speakers with Acoustics Measure, then press Refresh.";
    }
    // The user's own tweak curve, drawn around the 0 dB line.
    {
        std::vector<rc::TrimBand> bands;
        bool any = false;
        for (int b = 0; b < RoomCorrectionProcessor::numTrimBands; ++b)
        {
            auto* f = trimParam (b, "Freq"); auto* gn = trimParam (b, "Gain"); auto* q = trimParam (b, "Q");
            bands.push_back ({ (double) f->convertFrom0to1 (f->getValue()), (double) gn->convertFrom0to1 (gn->getValue()), (double) q->convertFrom0to1 (q->getValue()) });
            any = any || bands.back().gainDb != 0.0;
        }
        if (any)
        {
            const auto g = rc::makeGrid();
            std::vector<double> t (g.size());
            for (size_t i = 0; i < g.size(); ++i) t[i] = rc::trimDb (bands, g.f[i]);
            auto c = ResponsePlot::fromGrid ("Your tweaks", colours::tweaks, g, t); c.thickness = 1.6f; curves.push_back (c);
        }
    }
    if (! s.headphones && s.useRewEq)
        text << "\nSource: REW EQ " << (proc.rewName.isNotEmpty() ? proc.rewName + "  (" + juce::String ((int) s.rewL.size()) + " / " + juce::String ((int) s.rewR.size()) + " filters)"
                                                                 : juce::String ("- no file loaded yet, press Load REW EQ..."));
    if (corr) text << "\nHeadroom " << juce::String (corr->headroomDb, 1) << " dB (prevents clipping from boosts)";
    info.setText (text, juce::dontSendNotification);
    plot.setCurves (std::move (curves));
}

void RoomCorrectionEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
    g.drawText ("Reluctant Astronaut Acoustics", 14, 8, 320, 26, juce::Justification::centredLeft);
}

void RoomCorrectionEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (26); // title row
    auto top = r.removeFromTop (34);
    enabledButton.setBounds (top.removeFromLeft (150).reduced (2));
    top.removeFromLeft (14);
    modeL.setBounds (top.removeFromLeft (82));
    modeBox.setBounds (top.removeFromLeft (170).reduced (2, 4));
    top.removeFromLeft (10);
    profileL.setBounds (top.removeFromLeft (86));
    refreshButton.setBounds (top.removeFromRight (70).reduced (2, 4));
    profileBox.setBounds (top.reduced (2, 4));

    info.setBounds (r.removeFromBottom (54));
    r.removeFromBottom (6);
    auto bottom = r.removeFromBottom (178);
    auto left = bottom.removeFromLeft (300);
    auto row = [&] (juce::Label& l, juce::Component& c) { auto a = left.removeFromTop (30); l.setBounds (a.removeFromLeft (60)); c.setBounds (a.reduced (2, 3)); };
    left.removeFromTop (4);
    row (targetL, speakerTargetBox); headphoneTargetBox.setBounds (speakerTargetBox.getBounds());
    row (filterL, phaseModeBox);
    row (lowLimitL, lowLimitBox);
    {
        auto a = left.removeFromTop (30);
        sourceL.setBounds (a.removeFromLeft (60));
        loadRewButton.setBounds (a.removeFromRight (110).reduced (2, 3));
        sourceBox.setBounds (a.reduced (2, 3));
    }
    levelMatchButton.setBounds (left.removeFromTop (26).withTrimmedLeft (60));
    latencyL.setBounds (left.removeFromTop (20).withTrimmedLeft (60));
    const int w = bottom.getWidth() / 5;
    for (auto [s, l] : { std::pair<juce::Slider*, juce::Label*> { &bass, &bassL }, { &tilt, &tiltL }, { &phaseAmount, &phaseL }, { &maxBoost, &boostL }, { &output, &outL } })
    {
        auto a = bottom.removeFromLeft (w);
        l->setBounds (a.removeFromTop (18));
        s->setBounds (a.reduced (6, 0));
    }
    r.removeFromBottom (4);
    auto tw = r.removeFromBottom (24);
    resetTweaksButton.setBounds (tw.removeFromRight (110).reduced (0, 1));
    tweakL.setBounds (tw);
    r.removeFromBottom (4); r.removeFromTop (8);
    plot.setBounds (r);
}
