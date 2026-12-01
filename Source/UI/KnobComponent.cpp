#include "KnobComponent.h"
#include "../Parameters.h"

using namespace juce;

namespace
{
    void setupRotary (Slider& s, AudioProcessorValueTreeState& state, const String& paramID)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        s.setMouseCursor (MouseCursor::UpDownResizeCursor);
        s.getProperties().set ("paramID", paramID);

        if (auto* p = state.getParameter (paramID))
            s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
}

KnobComponent::KnobComponent (AudioProcessorValueTreeState& state, const String& paramID,
                              const String& name, const String& minText, const String& maxText, Style st)
    : style (st), attachment (state, paramID, slider)
{
    setupRotary (slider, state, paramID);
    slider.getProperties().set ("valueInside", true);
    slider.setTooltip (name + " (drag, scroll, double-click to reset)");
    addAndMakeVisible (slider);

    const bool large = style == Style::large;

    nameLabel.setText (name, dontSendNotification);
    nameLabel.setJustificationType (Justification::centred);
    nameLabel.setFont (LookAndFeelDeEsser::font (large ? 13.0f : 11.0f, true));
    nameLabel.setColour (Label::textColourId, DeEsserColours::text);
    nameLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (nameLabel);

    for (auto* l : { &minLabel, &maxLabel })
    {
        l->setFont (LookAndFeelDeEsser::font (large ? 10.5f : 9.5f));
        l->setColour (Label::textColourId, DeEsserColours::textDim);
        l->setInterceptsMouseClicks (false, false);
        l->setBorderSize ({});
        addAndMakeVisible (l);
    }
    minLabel.setText (minText, dontSendNotification);
    maxLabel.setText (maxText, dontSendNotification);
    minLabel.setJustificationType (Justification::centredLeft);
    maxLabel.setJustificationType (Justification::centredRight);
}

void KnobComponent::resized()
{
    auto r = getLocalBounds();
    const bool large = style == Style::large;
    const int nameH = large ? 18 : 14;
    const int minMaxH = 12;

    nameLabel.setBounds (r.removeFromBottom (nameH));
    auto mm = r.removeFromBottom (minMaxH);

    const auto size = jmin (r.getWidth(), r.getHeight());
    auto knob = Rectangle<int> (size, size).withCentre (r.getCentre());
    slider.setBounds (knob);

    // min/max labels sit under the start/end points of the arc
    const int labelW = large ? 44 : 34;
    const int inset = size / 8;
    minLabel.setBounds (Rectangle<int> (knob.getX() + inset - labelW / 2, mm.getY() - (large ? 4 : 2), labelW, minMaxH)
                            .withX (jmax (0, knob.getX() + inset - labelW / 3)));
    maxLabel.setBounds (Rectangle<int> (knob.getRight() - inset - labelW + labelW / 3, mm.getY() - (large ? 4 : 2), labelW, minMaxH)
                            .withRightX (jmin (getWidth(), knob.getRight() - inset + labelW / 3)));
}

//==============================================================================
ValueDragLabel::ValueDragLabel (AudioProcessorValueTreeState& state, const String& paramID, Justification j)
    : attachment (state, paramID, *this)
{
    setupRotary (*this, state, paramID);
    setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    setMouseDragSensitivity (300);
    getProperties().set ("valueLabel", true);
    getProperties().set ("justification", j.getFlags());
    setMouseCursor (MouseCursor::UpDownLeftRightResizeCursor);

    if (auto* p = state.getParameter (paramID))
        setTooltip (p->getName (64) + ": drag or scroll to adjust, double-click to reset");
}

//==============================================================================
FrequencyRangeBar::FrequencyRangeBar (AudioProcessorValueTreeState& state)
    : lowLabel (state, ParamIDs::freqLow, Justification::centredLeft),
      highLabel (state, ParamIDs::freqHigh, Justification::centredRight),
      apvts (state)
{
    addAndMakeVisible (lowLabel);
    addAndMakeVisible (highLabel);
    apvts.addParameterListener (ParamIDs::freqLow, this);
    apvts.addParameterListener (ParamIDs::freqHigh, this);
    apvts.addParameterListener (ParamIDs::mode, this);
}

FrequencyRangeBar::~FrequencyRangeBar()
{
    apvts.removeParameterListener (ParamIDs::freqLow, this);
    apvts.removeParameterListener (ParamIDs::freqHigh, this);
    apvts.removeParameterListener (ParamIDs::mode, this);
    cancelPendingUpdate();
}

void FrequencyRangeBar::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (14);
    lowLabel.setBounds (r.removeFromLeft (70));
    highLabel.setBounds (r.removeFromRight (70));
}

void FrequencyRangeBar::paint (Graphics& g)
{
    using namespace DeEsserColours;

    auto bar = getLocalBounds().toFloat().removeFromTop (10.0f).reduced (1.0f, 0.0f);

    // Background spans 4..16 kHz (log); the selected range is highlighted.
    const float fMin = 4000.0f, fMax = 16000.0f;
    auto xFor = [&] (float hz)
    {
        const auto t = std::log (jlimit (fMin, fMax, hz) / fMin) / std::log (fMax / fMin);
        return bar.getX() + t * bar.getWidth();
    };

    g.setColour (track);
    g.fillRoundedRectangle (bar, 3.0f);

    auto lo = apvts.getRawParameterValue (ParamIDs::freqLow)->load();
    auto hi = jmax (apvts.getRawParameterValue (ParamIDs::freqHigh)->load(), lo * 1.2f);
    const bool allround = apvts.getRawParameterValue (ParamIDs::mode)->load() > 0.5f;

    // Allround widens the treated band: show that as a faint extension.
    if (allround)
    {
        auto wide = Rectangle<float>::leftTopRightBottom (xFor (lo * 0.8f), bar.getY(), xFor (hi * 1.25f), bar.getBottom());
        g.setColour (accent.withAlpha (0.18f));
        g.fillRoundedRectangle (wide, 3.0f);
    }

    auto sel = Rectangle<float>::leftTopRightBottom (xFor (lo), bar.getY(), xFor (hi), bar.getBottom());
    g.setGradientFill (ColourGradient (accent, sel.getX(), 0.0f, accent.withAlpha (0.08f), sel.getRight(), 0.0f, false));
    g.fillRoundedRectangle (sel, 3.0f);

    g.setColour (accent);
    g.fillRect (sel.getX(), bar.getY() - 1.0f, 2.0f, bar.getHeight() + 2.0f);
    g.setColour (accent.withAlpha (0.5f));
    g.fillRect (sel.getRight() - 2.0f, bar.getY() - 1.0f, 2.0f, bar.getHeight() + 2.0f);
}
