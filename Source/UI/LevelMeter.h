#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeelDeEsser.h"

/**
    Vertical peak meter, 0 dB .. -42 dB. Green below -6 dB, yellow -6..-3 dB,
    red above -3 dB. Peak hold with a slow decay. Values are pushed from the
    editor's timer (call update() at a steady rate).
*/
class LevelMeter : public juce::Component
{
public:
    static constexpr float minDb = -42.0f;

    explicit LevelMeter (int numChannels = 2);

    /** linear peak values since the last call */
    void update (float peakLeft, float peakRight, float elapsedSeconds);

    void paint (juce::Graphics&) override;

private:
    struct Channel { float levelDb = minDb, holdDb = minDb, holdTime = 0.0f; };
    std::array<Channel, 2> channels;
    int numChannels;
};

/** Small gain-reduction meter: numeric readout ("-7.2  -5.1") and red bars. */
class GainReductionMeter : public juce::Component
{
public:
    static constexpr float maxGrDb = 24.0f;

    /** gain changes in dB (<= 0) since the last call */
    void update (float grLeftDb, float grRightDb, float elapsedSeconds);

    void paint (juce::Graphics&) override;

private:
    std::array<float, 2> grDb { 0.0f, 0.0f };      // smoothed bar value
    std::array<float, 2> textDb { 0.0f, 0.0f };    // held readout
    std::array<float, 2> textHold { 0.0f, 0.0f };
};
