#include "WaveformDisplay.h"

using namespace juce;

WaveformDisplay::WaveformDisplay (DeEsserAudioProcessor& p)
    : processor (p), history ((size_t) historySize)
{
    thresholdParam = processor.apvts.getParameter (ParamIDs::threshold);
    setOpaque (true);
    startTimerHz (30);
}

WaveformDisplay::~WaveformDisplay()
{
    stopTimer();
}

void WaveformDisplay::timerCallback()
{
    bool any = false;
    processor.waveFifo.popAll ([this, &any] (const WaveFrame& f)
    {
        if (frozen)
            return;
        history[(size_t) writeIndex] = f;
        writeIndex = (writeIndex + 1) % historySize;
        any = true;
    });

    if (any || draggingThreshold)
        repaint();
}

float WaveformDisplay::dbToY (float db, Rectangle<float> a) const
{
    return jmap (jlimit (minDb, 0.0f, db), minDb, 0.0f, a.getBottom(), a.getY());
}

float WaveformDisplay::yToDb (float y, Rectangle<float> a) const
{
    return jmap (y, a.getBottom(), a.getY(), minDb, 0.0f);
}

void WaveformDisplay::paint (Graphics& g)
{
    using namespace DeEsserColours;

    auto bounds = getLocalBounds().toFloat();
    g.fillAll (background);
    g.setColour (display);
    g.fillRoundedRectangle (bounds, 4.0f);

    const auto area = plotArea();
    const auto thrDb = processor.apvts.getRawParameterValue (ParamIDs::threshold)->load();
    const auto thrY  = dbToY (thrDb, area);

    // ---- grid ----
    g.setFont (LookAndFeelDeEsser::font (9.0f));
    for (auto db : { -6.0f, -12.0f, -18.0f, -24.0f, -30.0f, -36.0f })
    {
        const auto y = dbToY (db, area);
        g.setColour (Colours::white.withAlpha (0.045f));
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawText (String (roundToInt (db)), Rectangle<float> (area.getRight() - 24.0f, y - 10.0f, 22.0f, 10.0f),
                    Justification::centredRight, false);
    }

    // ---- waveform columns (newest on the right) ----
    const int numCols = jmin (historySize, (int) area.getWidth());
    RectangleList<float> normal, hot, hotTops;
    Path detPath, grPath;
    bool detStarted = false;

    const auto grH = area.getHeight() * 0.45f;
    grPath.startNewSubPath (area.getRight(), area.getY());

    for (int c = 0; c < numCols; ++c)
    {
        const int idx = (writeIndex - 1 - c + historySize * 2) % historySize;
        const auto& f = history[(size_t) idx];
        const auto x = area.getRight() - 1.0f - (float) c;

        const auto peakDb = Decibels::gainToDecibels (f.peak, minDb - 10.0f);
        const auto isHot = f.detDb > thrDb;

        if (peakDb > minDb)
        {
            const auto y = dbToY (peakDb, area);
            auto col = Rectangle<float>::leftTopRightBottom (x, y, x + 1.0f, area.getBottom());

            if (isHot)
            {
                hot.addWithoutMerging (col);
                if (y < thrY)
                    hotTops.addWithoutMerging (col.withBottom (thrY));
            }
            else
            {
                normal.addWithoutMerging (col);
            }
        }

        if (showDetector)
        {
            const auto dy = dbToY (f.detDb, area);
            if (! detStarted) { detPath.startNewSubPath (x, dy); detStarted = true; }
            else detPath.lineTo (x, dy);
        }

        if (showGainReduction)
            grPath.lineTo (x, area.getY() + grH * jlimit (0.0f, 1.0f, -f.grDb / 24.0f));
    }

    g.setGradientFill (ColourGradient (wave, 0.0f, area.getY(), wave.darker (0.9f), 0.0f, area.getBottom(), false));
    g.fillRectList (normal);
    g.setGradientFill (ColourGradient (wave.brighter (0.4f), 0.0f, area.getY(), wave.darker (0.4f), 0.0f, area.getBottom(), false));
    g.fillRectList (hot);
    g.setColour (waveHot);
    g.fillRectList (hotTops);

    if (showDetector && detStarted)
    {
        g.setColour (accent.withAlpha (0.3f));
        g.strokePath (detPath, PathStrokeType (1.0f));
    }

    if (showGainReduction)
    {
        grPath.lineTo (area.getRight() - (float) numCols, area.getY());
        grPath.closeSubPath();
        g.setColour (red.withAlpha (0.35f));
        g.fillPath (grPath);
        g.setColour (red.brighter (0.3f).withAlpha (0.8f));
        g.strokePath (grPath, PathStrokeType (1.0f));
    }

    // ---- threshold line ----
    g.setColour (thresholdLine.withAlpha (hoverThreshold || draggingThreshold ? 1.0f : 0.9f));
    g.fillRect (area.getX(), thrY - (hoverThreshold || draggingThreshold ? 1.0f : 0.5f), area.getWidth(),
                hoverThreshold || draggingThreshold ? 2.0f : 1.0f);

    auto tag = [&g] (const String& txt, Rectangle<float> r, Colour c)
    {
        const auto f = LookAndFeelDeEsser::font (10.0f, true);
        const auto w = GlyphArrangement::getStringWidth (f, txt) + 8.0f;
        g.setColour (display.withAlpha (0.75f));
        g.fillRoundedRectangle (r.withWidth (w), 2.0f);
        g.setColour (c);
        g.setFont (f);
        g.drawText (txt, r.withWidth (w), Justification::centred, false);
    };

    tag ("THRESHOLD " + String (thrDb, 1) + " dB",
         Rectangle<float> (area.getX() + 4.0f, jlimit (area.getY(), area.getBottom() - 13.0f, thrY - 14.0f), 10.0f, 13.0f),
         thresholdLine);

    // detected sibilance frequency (Single Vocal + Wide Band)
    if (const auto hz = processor.sibilanceHz.load(); hz > 0.0f)
    {
        tag ("SIBILANCE " + formatFrequency (hz),
             Rectangle<float> (area.getRight() - 130.0f, area.getY() + 2.0f, 10.0f, 13.0f), accent);
    }

    if (frozen)
    {
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText ("FROZEN", area.reduced (6.0f).removeFromBottom (12.0f), Justification::bottomLeft, false);
    }

    g.setColour (panelEdge);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
}

//==============================================================================
bool WaveformDisplay::isNearThresholdLine (float y) const
{
    const auto thrDb = processor.apvts.getRawParameterValue (ParamIDs::threshold)->load();
    return std::abs (y - dbToY (thrDb, plotArea())) < 5.0f;
}

void WaveformDisplay::mouseMove (const MouseEvent& e)
{
    const auto near = isNearThresholdLine ((float) e.y);
    if (near != hoverThreshold)
    {
        hoverThreshold = near;
        setMouseCursor (near ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

void WaveformDisplay::mouseDown (const MouseEvent& e)
{
    if (thresholdParam != nullptr && isNearThresholdLine ((float) e.y))
    {
        draggingThreshold = true;
        thresholdParam->beginChangeGesture();
    }
}

void WaveformDisplay::mouseDrag (const MouseEvent& e)
{
    if (draggingThreshold && thresholdParam != nullptr)
    {
        const auto db = yToDb ((float) e.y, plotArea());
        thresholdParam->setValueNotifyingHost (thresholdParam->convertTo0to1 (db));
    }
}

void WaveformDisplay::mouseUp (const MouseEvent&)
{
    if (draggingThreshold && thresholdParam != nullptr)
        thresholdParam->endChangeGesture();
    draggingThreshold = false;
    repaint();
}

void WaveformDisplay::mouseDoubleClick (const MouseEvent&)
{
    setFrozen (! frozen);
}
