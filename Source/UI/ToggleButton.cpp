#include "ToggleButton.h"

using namespace juce;

SegmentedChoice::SegmentedChoice (AudioProcessorValueTreeState& state, const String& paramID,
                                  const StringArray& labels, Colour selectedColour)
{
    auto* param = state.getParameter (paramID);
    jassert (param != nullptr);

    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new ToggleButton (labels[i]));
        b->getProperties().set ("accent", (int64) selectedColour.getARGB());
        b->getProperties().set ("paramID", paramID);
        b->setClickingTogglesState (false);
        b->setMouseCursor (MouseCursor::PointingHandCursor);

        int edges = 0;
        if (i > 0)                  edges |= Button::ConnectedOnLeft;
        if (i < labels.size() - 1)  edges |= Button::ConnectedOnRight;
        b->setConnectedEdges (edges);

        b->onClick = [this, i] { if (attachment != nullptr) attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }

    attachment = std::make_unique<ParameterAttachment> (*param, [this] (float v) { parameterChanged (v); }, nullptr);
    attachment->sendInitialUpdate();
}

void SegmentedChoice::parameterChanged (float newValue)
{
    const auto index = roundToInt (newValue);
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, dontSendNotification);
}

void SegmentedChoice::resized()
{
    auto r = getLocalBounds();
    const auto w = r.getWidth() / jmax (1, buttons.size());
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (i == buttons.size() - 1 ? r : r.removeFromLeft (w));
}

//==============================================================================
IconButton::IconButton (const String& name, Path iconPath, Colour on)
    : Button (name), icon (std::move (iconPath)), onColour (on)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void IconButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    using namespace DeEsserColours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();

    auto bg = buttonOff.darker (0.25f);
    if (highlighted) bg = bg.brighter (0.15f);
    if (down) bg = bg.darker (0.2f);
    g.setColour (bg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (on ? onColour.withAlpha (0.9f) : panelEdge.brighter (0.25f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    if ((bool) getProperties()["learnArmed"])
    {
        g.setColour (red);
        g.drawRoundedRectangle (r, 3.0f, 2.0f);
    }

    auto iconArea = r.reduced (r.getHeight() * 0.22f);
    if (label.isNotEmpty())
        iconArea = iconArea.removeFromLeft (iconArea.getHeight());

    const auto iconColour = on ? onColour : (highlighted ? DeEsserColours::text.brighter (0.2f) : DeEsserColours::text);
    g.setColour (iconColour);
    g.fillPath (icon, icon.getTransformToScaleToFit (iconArea, true));

    if (label.isNotEmpty())
    {
        g.setFont (LookAndFeelDeEsser::font (11.0f, true));
        g.drawText (label, r.withTrimmedLeft (iconArea.getRight() - r.getX() + 4.0f), Justification::centredLeft, false);
    }
}

ParameterIconToggle::ParameterIconToggle (AudioProcessorValueTreeState& state, const String& paramID,
                                          Path iconPath, Colour on)
    : IconButton (paramID, std::move (iconPath), on),
      attachment (state, paramID, *this)
{
    setClickingTogglesState (true);
    getProperties().set ("paramID", paramID);
}
