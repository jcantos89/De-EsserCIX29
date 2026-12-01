#include "PluginEditor.h"

using namespace juce;

namespace
{
    void styleCaption (Label& l, const String& text, float size = 11.0f)
    {
        l.setText (text, dontSendNotification);
        l.setFont (LookAndFeelDeEsser::font (size, true));
        l.setJustificationType (Justification::centred);
        l.setColour (Label::textColourId, DeEsserColours::text);
        l.setInterceptsMouseClicks (false, false);
    }

    String formatDb (float db)
    {
        return db <= -99.0f ? String ("-inf dB") : String (db, 1) + " dB";
    }

    /** Finds the parameter ID attached to a component or one of its parents. */
    String findParamID (Component* c, Component* stopAt, Component*& owner)
    {
        for (; c != nullptr && c != stopAt; c = c->getParentComponent())
            if (c->getProperties().contains ("paramID"))
            {
                owner = c;
                return c->getProperties()["paramID"].toString();
            }
        owner = nullptr;
        return {};
    }
}

//==============================================================================
DeEsserAudioProcessorEditor::DeEsserAudioProcessorEditor (DeEsserAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      waveform (p),
      thresholdKnob  (p.apvts, ParamIDs::threshold,  "THRESHOLD",   "-20 dB", "0 dB",  KnobComponent::Style::large),
      rangeKnob      (p.apvts, ParamIDs::range,      "RANGE",       "0 dB",   "24 dB", KnobComponent::Style::large),
      stereoLinkKnob (p.apvts, ParamIDs::stereoLink, "STEREO LINK", "0",      "100",   KnobComponent::Style::small),
      lookaheadKnob  (p.apvts, ParamIDs::lookahead,  "LOOKAHEAD",   "0 ms",   "15 ms", KnobComponent::Style::small),
      modeChoice      (p.apvts, ParamIDs::mode,      { "SINGLE VOCAL", "ALLROUND" }, DeEsserColours::red),
      bandChoice      (p.apvts, ParamIDs::bandType,  { "WIDE BAND", "SPLIT BAND" }, DeEsserColours::accent),
      sideChainChoice (p.apvts, ParamIDs::sideChain, { "In", "Ext" },               DeEsserColours::accent),
      linkPower      (p.apvts, ParamIDs::stereoLinkOn, LookAndFeelDeEsser::powerIcon(),     DeEsserColours::accent),
      auditionButton (p.apvts, ParamIDs::audition,     LookAndFeelDeEsser::headphoneIcon(), DeEsserColours::accent),
      freqBar (p.apvts)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (waveform);
    addAndMakeVisible (peakMeter);
    addAndMakeVisible (grMeter);

    for (auto* k : { &thresholdKnob, &rangeKnob, &stereoLinkKnob, &lookaheadKnob })
        addAndMakeVisible (k);

    displayButton.setText ("DISPLAY");
    displayButton.setTooltip ("Display options");
    displayButton.onClick = [this] { showDisplayMenu(); };
    addAndMakeVisible (displayButton);

    addAndMakeVisible (modeChoice);
    addAndMakeVisible (bandChoice);
    addAndMakeVisible (sideChainChoice);
    addAndMakeVisible (freqBar);

    linkPower.setTooltip ("Stereo link on/off");
    addAndMakeVisible (linkPower);

    auditionButton.setTooltip ("Audition: listen only to what the de-esser removes");
    addAndMakeVisible (auditionButton);
    styleCaption (auditionLabel, "Audition", 12.0f);
    auditionLabel.setJustificationType (Justification::centredLeft);
    addAndMakeVisible (auditionLabel);

    modeChoice.getButton (0).setTooltip ("Single vocal: focused sibilance band, full ratio");
    modeChoice.getButton (1).setTooltip ("Allround: wider band, gentler ratio and release (full mixes)");
    bandChoice.getButton (0).setTooltip ("Wide band: dynamic cut of the sibilance band only");
    bandChoice.getButton (1).setTooltip ("Split band: LR4 crossover at Frequency Low, only the high band is compressed");
    sideChainChoice.getButton (0).setTooltip ("Detect from the main input");

    // ---- bottom status bar ----
    midiLearnButton.setClickingTogglesState (false);
    midiLearnButton.setTooltip ("Click, then touch a control and move a MIDI CC. Right-click for options.");
    midiLearnButton.onClick = [this] { setMidiLearn (! processor.midiLearnActive.load()); };
    addAndMakeVisible (midiLearnButton);
    midiLearnButton.addMouseListener (this, false);

    oversamplingButton.setTooltip ("Click to cycle Off / 2x / 4x");
    oversamplingButton.getProperties().set ("paramID", ParamIDs::oversampling);
    oversamplingButton.onClick = [this]
    {
        if (osAttachment != nullptr)
        {
            const auto current = roundToInt (processor.apvts.getRawParameterValue (ParamIDs::oversampling)->load());
            osAttachment->setValueAsCompleteGesture ((float) ((current + 1) % 3));
        }
    };
    addAndMakeVisible (oversamplingButton);

    if (auto* osParam = processor.apvts.getParameter (ParamIDs::oversampling))
    {
        osAttachment = std::make_unique<ParameterAttachment> (*osParam, [this] (float) { updateOversamplingText(); }, nullptr);
        osAttachment->sendInitialUpdate();
    }

    for (auto* l : { &inLabel, &outLabel })
    {
        styleCaption (*l, {}, 11.0f);
        addAndMakeVisible (l);
    }

    styleCaption (learnHint, {}, 11.0f);
    learnHint.setColour (Label::textColourId, Colours::white);
    learnHint.setColour (Label::backgroundColourId, DeEsserColours::red.withAlpha (0.9f));
    addChildComponent (learnHint);

    // Catch clicks on any child for MIDI learn
    addMouseListener (this, true);

    loadUiState();
    setSize (editorWidth, editorHeight);
    startTimerHz (30);
}

DeEsserAudioProcessorEditor::~DeEsserAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener (this);
    midiLearnButton.removeMouseListener (this);
    processor.midiLearnActive = false;
    processor.midiLearnTarget = -1;
    saveUiState();
    setLookAndFeel (nullptr);
}

//==============================================================================
void DeEsserAudioProcessorEditor::loadUiState()
{
    auto& ui = processor.uiState;
    waveform.setShowDetector ((bool) ui.getProperty ("showDetector", true));
    waveform.setShowGainReduction ((bool) ui.getProperty ("showGR", true));
}

void DeEsserAudioProcessorEditor::saveUiState()
{
    auto& ui = processor.uiState;
    ui.setProperty ("showDetector", waveform.getShowDetector(), nullptr);
    ui.setProperty ("showGR", waveform.getShowGainReduction(), nullptr);
}

void DeEsserAudioProcessorEditor::showDisplayMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Display");
    m.addItem ("Show sibilance detector level", true, waveform.getShowDetector(), [this]
    {
        waveform.setShowDetector (! waveform.getShowDetector());
        saveUiState();
    });
    m.addItem ("Show gain reduction curve", true, waveform.getShowGainReduction(), [this]
    {
        waveform.setShowGainReduction (! waveform.getShowGainReduction());
        saveUiState();
    });
    m.addItem ("Freeze waveform", true, waveform.isFrozen(), [this] { waveform.setFrozen (! waveform.isFrozen()); });

    // detector time constants live here too (they are regular automatable parameters)
    m.addSeparator();
    m.addSectionHeader ("Detector");
    auto addTimes = [this, &m] (const char* paramID, const String& title, std::initializer_list<float> values)
    {
        PopupMenu sub;
        auto* param = processor.apvts.getParameter (paramID);
        const auto current = processor.apvts.getRawParameterValue (paramID)->load();
        for (auto v : values)
            sub.addItem (String (v, v < 1.0f ? 1 : 0) + " ms", true, std::abs (current - v) < 0.01f, [param, v]
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (v));
                param->endChangeGesture();
            });
        m.addSubMenu (title + " (" + String (current, current < 10.0f ? 1 : 0) + " ms)", sub);
    };
    addTimes (ParamIDs::attack, "Attack", { 0.1f, 0.3f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f });
    addTimes (ParamIDs::release, "Release", { 10.0f, 20.0f, 35.0f, 50.0f, 80.0f, 120.0f, 200.0f });

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (displayButton));
}

//==============================================================================
void DeEsserAudioProcessorEditor::setMidiLearn (bool active)
{
    processor.midiLearnActive = active;
    processor.midiLearnTarget = -1;
    learnArmed = nullptr;
    learnArmedID = {};
    midiLearnButton.setToggleState (active, dontSendNotification);
    updateLearnHighlights();
}

void DeEsserAudioProcessorEditor::showMidiLearnMenu()
{
    PopupMenu m;
    m.addItem (processor.midiLearnActive.load() ? "Stop MIDI Learn" : "Start MIDI Learn",
               [this] { setMidiLearn (! processor.midiLearnActive.load()); });

    if (learnArmedID.isNotEmpty())
    {
        const auto idx = processor.getParameterIndexForID (learnArmedID);
        m.addItem ("Remove mapping for " + processor.getParameters()[idx]->getName (32), [this, idx]
        {
            for (auto& cc : processor.ccMapping)
                if (cc.load() == idx) cc.store (-1);
        });
    }

    m.addItem ("Clear all MIDI mappings", [this] { processor.clearMidiMappings(); });

    PopupMenu list;
    const auto& params = processor.getParameters();
    for (int i = 0; i < params.size(); ++i)
    {
        const auto desc = processor.getMidiMappingDescription (i);
        if (desc.isNotEmpty())
            list.addItem (params[i]->getName (32) + "  <-  " + desc, false, false, nullptr);
    }
    if (list.getNumItems() == 0)
        list.addItem ("(none)", false, false, nullptr);
    m.addSubMenu ("Current mappings", list);

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (midiLearnButton));
}

void DeEsserAudioProcessorEditor::armMidiLearn (Component* c)
{
    Component* owner = nullptr;
    const auto id = findParamID (c, this, owner);
    if (id.isEmpty())
        return;

    const auto idx = processor.getParameterIndexForID (id);
    if (idx < 0)
        return;

    learnArmed = owner;
    learnArmedID = id;
    processor.midiLearnTarget = idx;
    updateLearnHighlights();
}

void DeEsserAudioProcessorEditor::updateLearnHighlights()
{
    std::function<void (Component&)> clear = [&] (Component& comp)
    {
        if (comp.getProperties().contains ("learnArmed"))
        {
            comp.getProperties().remove ("learnArmed");
            comp.repaint();
        }
        for (auto* child : comp.getChildren())
            clear (*child);
    };
    clear (*this);

    if (learnArmed != nullptr && processor.midiLearnTarget.load() >= 0)
    {
        learnArmed->getProperties().set ("learnArmed", true);
        learnArmed->repaint();
    }

    const bool active = processor.midiLearnActive.load();
    learnHint.setVisible (active);
    if (active)
    {
        if (processor.midiLearnTarget.load() >= 0)
            learnHint.setText ("MIDI LEARN: move a MIDI controller to map \""
                                   + processor.getParameters()[processor.midiLearnTarget.load()]->getName (32) + "\"",
                               dontSendNotification);
        else
            learnHint.setText ("MIDI LEARN: click a control, then move a MIDI controller", dontSendNotification);
    }
    repaint();
}

void DeEsserAudioProcessorEditor::mouseDown (const MouseEvent& e)
{
    if (e.eventComponent == &midiLearnButton && e.mods.isPopupMenu())
    {
        showMidiLearnMenu();
        return;
    }

    if (processor.midiLearnActive.load() && e.eventComponent != &midiLearnButton)
        armMidiLearn (e.eventComponent);
}

//==============================================================================
void DeEsserAudioProcessorEditor::updateOversamplingText()
{
    const auto idx = roundToInt (processor.apvts.getRawParameterValue (ParamIDs::oversampling)->load());
    const char* names[] = { "Off", "2x", "4x" };
    oversamplingButton.setButtonText (String ("Oversampling: ") + names[jlimit (0, 2, idx)]);
    oversamplingButton.setToggleState (idx > 0, dontSendNotification);
}

void DeEsserAudioProcessorEditor::timerCallback()
{
    constexpr float dt = 1.0f / 30.0f;

    peakMeter.update (DeEsserAudioProcessor::exchangeMax (processor.outputPeak[0]),
                      DeEsserAudioProcessor::exchangeMax (processor.outputPeak[1]), dt);

    grMeter.update (processor.gainReductionDb[0].exchange (0.0f),
                    processor.gainReductionDb[1].exchange (0.0f), dt);

    auto follow = [dt] (float& shown, float linear)
    {
        const auto db = Decibels::gainToDecibels (linear, -100.0f);
        shown = db >= shown ? db : jmax (db, shown - 12.0f * dt);
    };
    follow (inDisplayDb,  DeEsserAudioProcessor::exchangeMax (processor.inputPeak));
    follow (outDisplayDb, DeEsserAudioProcessor::exchangeMax (processor.outputPeakAll));
    inLabel.setText ("In: " + formatDb (inDisplayDb), dontSendNotification);
    outLabel.setText ("Out: " + formatDb (outDisplayDb), dontSendNotification);

    // Ext side-chain: show when nothing is connected
    const bool scOk = processor.sideChainAvailable.load();
    auto& ext = sideChainChoice.getButton (1);
    ext.setAlpha (scOk ? 1.0f : 0.55f);
    ext.setTooltip (scOk ? "Detect from the external side-chain input"
                         : "No side-chain input connected: the main input is used for detection");

    // MIDI learn: the audio thread clears the target once a CC has been assigned
    if (processor.midiLearnActive.load() && learnArmed != nullptr && processor.midiLearnTarget.load() < 0)
    {
        learnArmed = nullptr;
        learnArmedID = {};
        updateLearnHighlights();
    }
}

//==============================================================================
void DeEsserAudioProcessorEditor::paint (Graphics& g)
{
    using namespace DeEsserColours;
    g.fillAll (background);

    auto panelRect = [&] (Rectangle<int> r)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 5.0f, 1.0f);
    };

    // header
    g.setColour (accent);
    g.setFont (LookAndFeelDeEsser::font (14.0f, true));
    g.drawText ("DE-ESSER", 12, 4, 80, 18, Justification::centredLeft);
    g.setColour (text);
    g.setFont (LookAndFeelDeEsser::font (14.0f));
    g.drawText ("CIX29", 84, 4, 60, 18, Justification::centredLeft);

    // control panels
    panelRect ({ 8, 154, 284, 182 });    // threshold + range
    panelRect ({ 298, 154, 172, 182 });  // display / mode / stereo link
    panelRect ({ 476, 154, 236, 182 });  // band / frequency / side chain / lookahead

    // captions
    g.setFont (LookAndFeelDeEsser::font (10.5f, true));
    g.setColour (textDim);
    g.drawText ("MODE", 298, 194, 172, 12, Justification::centred);
    g.drawText ("SIDE CHAIN", 484, 256, 110, 12, Justification::centred);
    g.drawText ("FREQUENCY", 476, 198, 236, 12, Justification::centred);

    // bottom bar
    g.setColour (panel.darker (0.25f));
    g.fillRect (0, 342, getWidth(), getHeight() - 342);
    g.setColour (panelEdge);
    g.fillRect (0, 342, getWidth(), 1);
}

void DeEsserAudioProcessorEditor::paintOverChildren (Graphics& g)
{
    if (processor.midiLearnActive.load())
    {
        g.setColour (DeEsserColours::red.withAlpha (0.8f));
        g.drawRect (getLocalBounds(), 2);
    }
}

void DeEsserAudioProcessorEditor::resized()
{
    // top: waveform, peak meter, GR meter
    waveform.setBounds (8, 26, 604, 122);
    peakMeter.setBounds (616, 26, 44, 122);
    grMeter.setBounds (664, 26, 48, 122);

    // main knobs
    thresholdKnob.setBounds (14, 160, 132, 172);
    rangeKnob.setBounds (154, 160, 132, 172);

    // centre panel
    displayButton.setBounds (334, 162, 100, 24);
    modeChoice.setBounds (306, 208, 156, 26);
    stereoLinkKnob.setBounds (340, 242, 72, 90);
    linkPower.setBounds (414, 266, 24, 24);

    // band / frequency / side chain / lookahead
    bandChoice.setBounds (484, 162, 220, 26);
    freqBar.setBounds (488, 214, 212, 34);
    sideChainChoice.setBounds (494, 270, 90, 24);
    lookaheadKnob.setBounds (612, 252, 72, 82);

    // bottom bar
    auditionButton.setBounds (10, 348, 26, 26);
    auditionLabel.setBounds (40, 348, 80, 26);
    midiLearnButton.setBounds (300, 349, 86, 24);
    oversamplingButton.setBounds (392, 349, 140, 24);
    inLabel.setBounds (538, 349, 84, 24);
    outLabel.setBounds (624, 349, 90, 24);

    learnHint.setBounds (100, 128, 420, 18);   // over the bottom of the waveform
}
