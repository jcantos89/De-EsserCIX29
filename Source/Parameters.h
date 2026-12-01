#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Parameter IDs and the APVTS layout. Every parameter is automatable. */
namespace ParamIDs
{
    inline constexpr auto threshold    = "threshold";
    inline constexpr auto range        = "range";
    inline constexpr auto mode         = "mode";          // 0 = Single Vocal, 1 = Allround
    inline constexpr auto bandType     = "bandType";      // 0 = Wide Band, 1 = Split Band
    inline constexpr auto freqLow      = "freqLow";
    inline constexpr auto freqHigh     = "freqHigh";
    inline constexpr auto stereoLink   = "stereoLink";
    inline constexpr auto stereoLinkOn = "stereoLinkOn";
    inline constexpr auto lookahead    = "lookahead";
    inline constexpr auto sideChain    = "sideChain";     // 0 = In, 1 = Ext
    inline constexpr auto oversampling = "oversampling";  // 0 = Off, 1 = 2x, 2 = 4x
    inline constexpr auto audition     = "audition";
    inline constexpr auto attack       = "attack";
    inline constexpr auto release      = "release";
    inline constexpr auto bypass       = "bypass";
}

namespace ParamRanges
{
    inline constexpr float thresholdMin = -20.0f, thresholdMax = 0.0f,  thresholdDef = -12.0f;
    inline constexpr float rangeMin     = 0.0f,   rangeMax     = 24.0f, rangeDef     = 12.0f;
    inline constexpr float freqLowMin   = 4000.0f,  freqLowMax  = 10000.0f, freqLowDef  = 7000.0f;
    inline constexpr float freqHighMin  = 8000.0f,  freqHighMax = 16000.0f, freqHighDef = 14000.0f;
    inline constexpr float lookaheadMax = 15.0f,  lookaheadDef = 5.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** "7 kHz", "7.4 kHz" */
juce::String formatFrequency (float hz);
