#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeelDeEsser.h"

/**
    A row of connected toggle buttons bound to an AudioParameterChoice
    (e.g. SINGLE VOCAL | ALLROUND). Selecting a segment sets the parameter.
*/
class SegmentedChoice : public juce::Component
{
public:
    SegmentedChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                     const juce::StringArray& labels, juce::Colour selectedColour);

    void resized() override;

    juce::ToggleButton& getButton (int index) { return *buttons[index]; }
    int getNumSegments() const { return buttons.size(); }

private:
    void parameterChanged (float newValue);

    juce::OwnedArray<juce::ToggleButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentedChoice)
};

/** Small square button that draws a vector icon (power, headphones, gear...). */
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& name, juce::Path iconPath, juce::Colour onColour);

    void setText (const juce::String& t) { label = t; repaint(); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Path icon;
    juce::Colour onColour;
    juce::String label;
};

/** IconButton bound to an AudioParameterBool. */
class ParameterIconToggle : public IconButton
{
public:
    ParameterIconToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                         juce::Path iconPath, juce::Colour onColour);

private:
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};
