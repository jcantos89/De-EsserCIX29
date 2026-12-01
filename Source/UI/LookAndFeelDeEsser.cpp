#include "LookAndFeelDeEsser.h"

using namespace juce;

LookAndFeelDeEsser::LookAndFeelDeEsser()
{
    using namespace DeEsserColours;

    setColourScheme ({ background, panel, panel, buttonOff, text, accent, Colours::black, accent, text });

    setColour (ResizableWindow::backgroundColourId, background);
    setColour (Label::textColourId, text);
    setColour (Slider::textBoxTextColourId, text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, accent);
    setColour (Slider::rotarySliderOutlineColourId, track);
    setColour (Slider::thumbColourId, Colours::white);
    setColour (TextButton::buttonColourId, panel);
    setColour (TextButton::buttonOnColourId, accent);
    setColour (TextButton::textColourOffId, text);
    setColour (TextButton::textColourOnId, Colours::black);
    setColour (ToggleButton::textColourId, text);
    setColour (PopupMenu::backgroundColourId, Colour (0xff2a2a2a));
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.85f));
    setColour (PopupMenu::highlightedTextColourId, Colours::black);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff2a2a2a));
    setColour (TooltipWindow::textColourId, text);
    setColour (TooltipWindow::outlineColourId, panelEdge);
    setColour (BubbleComponent::backgroundColourId, Colour (0xff2a2a2a));
    setColour (BubbleComponent::outlineColourId, panelEdge);
    setColour (TextEditor::backgroundColourId, Colour (0xff2a2a2a));
    setColour (TextEditor::textColourId, Colours::white);
    setColour (TextEditor::highlightColourId, accent.withAlpha (0.4f));
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, accent);
    setColour (CaretComponent::caretColourId, accent);
}

Font LookAndFeelDeEsser::font (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain));
}

Font LookAndFeelDeEsser::getLabelFont (Label& l)          { return font (jmin (13.0f, l.getFont().getHeight())); }
Font LookAndFeelDeEsser::getTextButtonFont (TextButton&, int h) { return font (jlimit (10.0f, 13.0f, (float) h * 0.55f)); }
Font LookAndFeelDeEsser::getPopupMenuFont()               { return font (13.0f); }

Label* LookAndFeelDeEsser::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (11.0f));
    return l;
}

//==============================================================================
void LookAndFeelDeEsser::drawRotarySlider (Graphics& g, int x, int y, int width, int height,
                                           float pos, float startAngle, float endAngle, Slider& slider)
{
    using namespace DeEsserColours;
    auto bounds = Rectangle<int> (x, y, width, height).toFloat();
    const bool hover = slider.isMouseOverOrDragging() && slider.isEnabled();

    if ((bool) slider.getProperties()["learnArmed"])
    {
        g.setColour (red);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.5f);
    }

    // ---- drag-to-edit value label (frequency bar labels) ----
    if ((bool) slider.getProperties()["valueLabel"])
    {
        g.setColour (hover ? accent : text);
        g.setFont (font (12.0f, true));
        auto j = (int) slider.getProperties().getWithDefault ("justification", Justification::centred);
        g.drawText (slider.getTextFromValue (slider.getValue()), bounds.reduced (2.0f, 0.0f), Justification (j), false);
        if (hover)
        {
            g.setColour (accent.withAlpha (0.35f));
            g.fillRect (bounds.removeFromBottom (1.0f).reduced (6.0f, 0.0f));
        }
        return;
    }

    const auto size   = jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const auto radius = size * 0.5f - 2.0f;
    const auto stroke = jmax (3.0f, size * 0.085f);
    const auto arcR   = radius - stroke * 0.5f;
    const auto angle  = startAngle + pos * (endAngle - startAngle);

    // track
    Path trackPath;
    trackPath.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (DeEsserColours::track);
    g.strokePath (trackPath, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // value arc
    if (slider.isEnabled() && pos > 0.001f)
    {
        Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setGradientFill (ColourGradient (accent.brighter (0.15f), centre.x - radius, centre.y + radius,
                                           Colour (0xffff8f00), centre.x + radius, centre.y - radius, false));
        g.strokePath (value, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // knob body
    const auto bodyR = arcR - stroke * 0.9f;
    auto body = Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
    g.setGradientFill (ColourGradient (Colour (0xff3c3c3c), body.getX(), body.getY(),
                                       Colour (0xff1a1a1a), body.getRight(), body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (Colour (0xff474747));
    g.drawEllipse (body.reduced (0.5f), 1.0f);

    if (hover)
    {
        g.setColour (Colours::white.withAlpha (0.04f));
        g.fillEllipse (body);
    }

    // indicator dot
    const auto dotR    = jmax (2.0f, size * 0.035f);
    const auto dotDist = bodyR - dotR * 2.2f;
    const auto dot = centre.getPointOnCircumference (dotDist, angle);
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (dotR * 2.0f, dotR * 2.0f).withCentre (dot));

    // value text
    if ((bool) slider.getProperties()["valueInside"])
    {
        g.setColour (Colours::white.withAlpha (slider.isEnabled() ? 0.92f : 0.4f));
        g.setFont (font (jlimit (9.0f, 15.0f, size * 0.14f), true));
        g.drawText (slider.getTextFromValue (slider.getValue()),
                    body.reduced (bodyR * 0.15f, 0.0f).translated (0.0f, size * 0.07f),
                    Justification::centred, false);
    }
}

//==============================================================================
void LookAndFeelDeEsser::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool down)
{
    using namespace DeEsserColours;
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    const Colour sel ((uint32) (int64) b.getProperties().getWithDefault ("accent", (int64) accent.getARGB()));
    auto bg = on ? sel : buttonOff;
    if (highlighted && ! on) bg = bg.brighter (0.12f);
    if (down) bg = bg.darker (0.15f);
    if (! b.isEnabled()) bg = bg.withMultipliedAlpha (0.5f);

    const auto edges = b.getConnectedEdgeFlags();
    const float cr = 3.0f;
    Path p;
    p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), cr, cr,
                           ! (edges & (Button::ConnectedOnLeft | Button::ConnectedOnTop)),
                           ! (edges & (Button::ConnectedOnRight | Button::ConnectedOnTop)),
                           ! (edges & (Button::ConnectedOnLeft | Button::ConnectedOnBottom)),
                           ! (edges & (Button::ConnectedOnRight | Button::ConnectedOnBottom)));
    g.setColour (bg);
    g.fillPath (p);

    if ((bool) b.getProperties()["learnArmed"])
    {
        g.setColour (Colours::white);
        g.strokePath (p, PathStrokeType (1.5f));
    }

    // text: dark on bright accents, white on dark/red ones
    Colour txt = textDim.brighter (0.2f);
    if (on)
        txt = sel.getPerceivedBrightness() > 0.6f ? Colour (0xff1a1a1a) : Colours::white;
    if (! b.isEnabled()) txt = txt.withMultipliedAlpha (0.5f);

    g.setColour (txt);
    g.setFont (font (jlimit (9.5f, 12.0f, r.getHeight() * 0.48f), true));
    g.drawFittedText (b.getButtonText(), r.toNearestInt().reduced (3, 0), Justification::centred, 1, 0.8f);
}

void LookAndFeelDeEsser::drawButtonBackground (Graphics& g, Button& b, const Colour& bgColour, bool highlighted, bool down)
{
    using namespace DeEsserColours;
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto bg = b.getToggleState() ? b.findColour (TextButton::buttonOnColourId) : bgColour;
    if (highlighted) bg = bg.brighter (0.1f);
    if (down) bg = bg.darker (0.2f);
    g.setColour (bg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (panelEdge.brighter (0.2f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

void LookAndFeelDeEsser::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    auto c = b.findColour (b.getToggleState() ? TextButton::textColourOnId : TextButton::textColourOffId);
    if (highlighted && ! b.getToggleState()) c = c.brighter (0.3f);
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred, 1);
}

//==============================================================================
void LookAndFeelDeEsser::drawLevelMeter (Graphics& g, int width, int height, float level)
{
    using namespace DeEsserColours;
    auto r = Rectangle<float> ((float) width, (float) height);
    g.setColour (display);
    g.fillRoundedRectangle (r, 2.0f);
    const auto db = Decibels::gainToDecibels (level, -42.0f);
    const auto prop = jlimit (0.0f, 1.0f, (db + 42.0f) / 42.0f);
    g.setColour (db > -3.0f ? meterRed : (db > -6.0f ? meterYellow : meterGreen));
    g.fillRect (r.reduced (1.0f).withWidth ((r.getWidth() - 2.0f) * prop));
}

void LookAndFeelDeEsser::drawVerticalPeakMeter (Graphics& g, Rectangle<float> r, float levelDb, float holdDb, float minDb) const
{
    using namespace DeEsserColours;
    g.setColour (display);
    g.fillRect (r);

    auto toY = [&] (float db) { return jmap (jlimit (minDb, 0.0f, db), minDb, 0.0f, r.getBottom(), r.getY()); };

    const auto inner = r.reduced (1.0f);
    const auto yLevel = toY (levelDb);
    const auto yYellow = toY (-6.0f), yRed = toY (-3.0f);

    // green / yellow / red zones, filled up to the current level
    auto fillZone = [&] (float zoneTop, float zoneBottom, Colour c)
    {
        const auto top = jmax (zoneTop, yLevel);
        if (zoneBottom > top)
        {
            g.setColour (c);
            g.fillRect (Rectangle<float>::leftTopRightBottom (inner.getX(), top, inner.getRight(), zoneBottom));
        }
    };
    fillZone (yYellow, inner.getBottom(), meterGreen);
    fillZone (yRed, yYellow, meterYellow);
    fillZone (inner.getY(), yRed, meterRed);

    // segment gaps
    g.setColour (display.withAlpha (0.55f));
    for (float y = inner.getBottom() - 3.0f; y > inner.getY(); y -= 3.0f)
        g.fillRect (inner.getX(), y, inner.getWidth(), 1.0f);

    // peak hold
    if (holdDb > minDb)
    {
        const auto yh = toY (holdDb);
        g.setColour (holdDb > -3.0f ? meterRed : (holdDb > -6.0f ? meterYellow : Colours::white.withAlpha (0.85f)));
        g.fillRect (inner.getX(), yh - 1.0f, inner.getWidth(), 2.0f);
    }
}

//==============================================================================
Path LookAndFeelDeEsser::gearIcon()
{
    Path p;
    const int teeth = 8;
    const float ro = 1.0f, ri = 0.78f;
    for (int i = 0; i < teeth * 2; ++i)
    {
        const auto a0 = MathConstants<float>::twoPi * (float) i / (float) (teeth * 2);
        const auto a1 = MathConstants<float>::twoPi * (float) (i + 1) / (float) (teeth * 2);
        const auto r = (i % 2 == 0) ? ro : ri;
        const auto pA = Point<float>().getPointOnCircumference (r, a0 + 0.06f);
        const auto pB = Point<float>().getPointOnCircumference (r, a1 - 0.06f);
        if (i == 0) p.startNewSubPath (pA); else p.lineTo (pA);
        p.lineTo (pB);
    }
    p.closeSubPath();
    p.addEllipse (-0.35f, -0.35f, 0.7f, 0.7f);
    p.setUsingNonZeroWinding (false);
    return p;
}

Path LookAndFeelDeEsser::headphoneIcon()
{
    Path p;
    // headband
    Path band;
    band.addCentredArc (0.0f, 0.0f, 0.82f, 0.82f, 0.0f, -MathConstants<float>::halfPi * 1.05f, MathConstants<float>::halfPi * 1.05f, true);
    PathStrokeType (0.16f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (p, band);
    // ear cups
    p.addRoundedRectangle (-0.95f, 0.05f, 0.42f, 0.8f, 0.12f);
    p.addRoundedRectangle (0.53f, 0.05f, 0.42f, 0.8f, 0.12f);
    return p;
}

Path LookAndFeelDeEsser::powerIcon()
{
    Path arc, p;
    arc.addCentredArc (0.0f, 0.0f, 0.75f, 0.75f, 0.0f, 0.65f, MathConstants<float>::twoPi - 0.65f, true);
    PathStrokeType (0.17f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (p, arc);
    Path line;
    line.startNewSubPath (0.0f, -0.95f);
    line.lineTo (0.0f, -0.15f);
    Path stroked;
    PathStrokeType (0.17f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (stroked, line);
    p.addPath (stroked);
    return p;
}
