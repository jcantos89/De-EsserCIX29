#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeelDeEsser.h"

/**
    Rotary knob bound to an APVTS parameter, with a name label underneath and
    min/max labels at the ends of the 270-degree arc. Double-click resets.
*/
class KnobComponent : public juce::Component
{
public:
    enum class Style { large, small };

    KnobComponent (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                   const juce::String& name, const juce::String& minText, const juce::String& maxText,
                   Style style);

    void resized() override;

    juce::Slider& getSlider() noexcept { return slider; }

    /** Area of the knob itself, in this component's coordinates. */
    juce::Rectangle<int> getKnobBounds() const { return slider.getBounds(); }

private:
    Style style;
    juce::Slider slider;
    juce::Label nameLabel, minLabel, maxLabel;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobComponent)
};

/**
    A value label that can be dragged (up/down or left/right), scrolled or double-clicked
    to reset. Used for the Frequency Low / High readouts on the frequency range bar.
*/
class ValueDragLabel : public juce::Slider
{
public:
    ValueDragLabel (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                    juce::Justification justification);

private:
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

/** Yellow-to-dark gradient bar with draggable Frequency Low / High labels. */
class FrequencyRangeBar : public juce::Component,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::AsyncUpdater
{
public:
    explicit FrequencyRangeBar (juce::AudioProcessorValueTreeState& state);
    ~FrequencyRangeBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    ValueDragLabel lowLabel, highLabel;

private:
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { repaint(); }

    juce::AudioProcessorValueTreeState& apvts;
};
