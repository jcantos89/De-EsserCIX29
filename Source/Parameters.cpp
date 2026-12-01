#include "Parameters.h"

juce::String formatFrequency (float hz)
{
    const auto k = hz / 1000.0f;
    const auto rounded = std::round (k * 10.0f) / 10.0f;
    if (std::abs (rounded - std::round (rounded)) < 0.05f)
        return juce::String (juce::roundToInt (rounded)) + " kHz";
    return juce::String (rounded, 1) + " kHz";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    using namespace ParamRanges;

    AudioProcessorValueTreeState::ParameterLayout layout;
    const int version = 1;

    auto dbAttr = AudioParameterFloatAttributes()
                      .withLabel ("dB")
                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })
                      .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });

    auto hzAttr = AudioParameterFloatAttributes()
                      .withLabel ("Hz")
                      .withStringFromValueFunction ([] (float v, int) { return formatFrequency (v); })
                      .withValueFromStringFunction ([] (const String& s)
                      {
                          auto v = s.getFloatValue();
                          return (s.containsIgnoreCase ("k") || v < 100.0f) ? v * 1000.0f : v;
                      });

    auto pctAttr = AudioParameterFloatAttributes()
                       .withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })
                       .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });

    auto msAttr = AudioParameterFloatAttributes()
                      .withLabel ("ms")
                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; })
                      .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::threshold, version }, "Threshold",
                                                       NormalisableRange<float> (thresholdMin, thresholdMax, 0.1f),
                                                       thresholdDef, dbAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::range, version }, "Range",
                                                       NormalisableRange<float> (rangeMin, rangeMax, 0.1f),
                                                       rangeDef, dbAttr));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::mode, version }, "Mode",
                                                        StringArray { "Single Vocal", "Allround" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::bandType, version }, "Band Type",
                                                        StringArray { "Wide Band", "Split Band" }, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::freqLow, version }, "Frequency Low",
                                                       NormalisableRange<float> (freqLowMin, freqLowMax, 100.0f),
                                                       freqLowDef, hzAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::freqHigh, version }, "Frequency High",
                                                       NormalisableRange<float> (freqHighMin, freqHighMax, 100.0f),
                                                       freqHighDef, hzAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::stereoLink, version }, "Stereo Link",
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f),
                                                       100.0f, pctAttr));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::stereoLinkOn, version }, "Stereo Link On", true));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::lookahead, version }, "Lookahead",
                                                       NormalisableRange<float> (0.0f, lookaheadMax, 0.1f),
                                                       lookaheadDef, msAttr));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::sideChain, version }, "Side Chain",
                                                        StringArray { "In", "Ext" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::oversampling, version }, "Oversampling",
                                                        StringArray { "Off", "2x", "4x" }, 0));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::audition, version }, "Audition", false));

    // Detector time constants ("tunable"): host-automatable, not on the main panel.
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::attack, version }, "Attack",
                                                       NormalisableRange<float> (0.1f, 10.0f, 0.01f, 0.5f),
                                                       1.0f, msAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::release, version }, "Release",
                                                       NormalisableRange<float> (5.0f, 250.0f, 0.1f, 0.5f),
                                                       50.0f, msAttr));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bypass, version }, "Bypass", false));

    return layout;
}
