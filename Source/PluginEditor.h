#pragma once

#include "PluginProcessor.h"
#include "UI/LookAndFeelDeEsser.h"
#include "UI/WaveformDisplay.h"
#include "UI/KnobComponent.h"
#include "UI/ToggleButton.h"
#include "UI/LevelMeter.h"

class DeEsserAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit DeEsserAudioProcessorEditor (DeEsserAudioProcessor&);
    ~DeEsserAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int editorWidth = 720, editorHeight = 380;

private:
    void timerCallback() override;
    void showDisplayMenu();
    void showMidiLearnMenu();
    void setMidiLearn (bool active);
    void armMidiLearn (juce::Component* c);
    void updateOversamplingText();
    void updateLearnHighlights();
    void loadUiState();
    void saveUiState();

    DeEsserAudioProcessor& processor;
    LookAndFeelDeEsser lnf;
    juce::TooltipWindow tooltips { this, 600 };

    WaveformDisplay waveform;
    LevelMeter peakMeter { 2 };
    GainReductionMeter grMeter;

    KnobComponent thresholdKnob, rangeKnob, stereoLinkKnob, lookaheadKnob;

    IconButton displayButton { "display", LookAndFeelDeEsser::gearIcon(), DeEsserColours::accent };
    SegmentedChoice modeChoice, bandChoice, sideChainChoice;
    ParameterIconToggle linkPower, auditionButton;
    FrequencyRangeBar freqBar;

    juce::Label auditionLabel;
    juce::TextButton midiLearnButton { "MIDI Learn" }, oversamplingButton;
    juce::Label inLabel, outLabel, learnHint;

    std::unique_ptr<juce::ParameterAttachment> osAttachment;

    float inDisplayDb = -100.0f, outDisplayDb = -100.0f;
    juce::Component::SafePointer<juce::Component> learnArmed;
    juce::String learnArmedID;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeEsserAudioProcessorEditor)
};
