#include "LevelMeter.h"

using namespace juce;

LevelMeter::LevelMeter (int n) : numChannels (jlimit (1, 2, n)) {}

void LevelMeter::update (float peakL, float peakR, float dt)
{
    const float peaks[2] = { peakL, peakR };
    constexpr float fallDbPerSec = 26.0f, holdSeconds = 1.5f, holdFallDbPerSec = 6.0f;

    for (size_t i = 0; i < 2; ++i)
    {
        auto& c = channels[i];
        const auto db = Decibels::gainToDecibels (peaks[i], minDb - 1.0f);

        c.levelDb = db >= c.levelDb ? db : jmax (db, c.levelDb - fallDbPerSec * dt);

        if (db >= c.holdDb)
        {
            c.holdDb = db;
            c.holdTime = 0.0f;
        }
        else
        {
            c.holdTime += dt;
            if (c.holdTime > holdSeconds)
                c.holdDb = jmax (minDb - 1.0f, c.holdDb - holdFallDbPerSec * dt);
        }
    }
    repaint();
}

void LevelMeter::paint (Graphics& g)
{
    using namespace DeEsserColours;
    auto* lnf = dynamic_cast<LookAndFeelDeEsser*> (&getLookAndFeel());

    auto r = getLocalBounds().toFloat();
    auto scale = r.removeFromLeft (20.0f);
    auto bars = r.reduced (1.0f, 4.0f);
    scale = scale.withY (bars.getY()).withHeight (bars.getHeight());

    // dB scale
    g.setFont (LookAndFeelDeEsser::font (9.0f));
    for (auto db : { 0.0f, -6.0f, -12.0f, -24.0f, -42.0f })
    {
        const auto y = jmap (db, minDb, 0.0f, scale.getBottom(), scale.getY());
        g.setColour (textDim);
        g.drawText (String (roundToInt (std::abs (db))), Rectangle<float> (0.0f, y - 5.0f, scale.getWidth() - 3.0f, 10.0f),
                    Justification::centredRight, false);
        g.setColour (panelEdge);
        g.fillRect (scale.getRight() - 2.0f, y, 2.0f, 1.0f);
    }

    const auto gap = 2.0f;
    const auto w = (bars.getWidth() - gap * (float) (numChannels - 1)) / (float) numChannels;
    for (int i = 0; i < numChannels; ++i)
    {
        auto bar = bars.withWidth (w).translated ((w + gap) * (float) i, 0.0f);
        if (lnf != nullptr)
            lnf->drawVerticalPeakMeter (g, bar, channels[(size_t) i].levelDb, channels[(size_t) i].holdDb, minDb);
    }
}

//==============================================================================
void GainReductionMeter::update (float l, float r, float dt)
{
    const float in[2] = { l, r };
    for (size_t i = 0; i < 2; ++i)
    {
        const auto v = jlimit (-maxGrDb, 0.0f, in[i]);
        grDb[i] = v <= grDb[i] ? v : jmin (0.0f, jmin (v, grDb[i] + 30.0f * dt));   // fast attack, ~30 dB/s release

        if (v <= textDb[i]) { textDb[i] = v; textHold[i] = 0.0f; }
        else if ((textHold[i] += dt) > 0.6f) textDb[i] = jmin (0.0f, jmin (v, textDb[i] + 20.0f * dt));
    }
    repaint();
}

void GainReductionMeter::paint (Graphics& g)
{
    using namespace DeEsserColours;
    auto r = getLocalBounds().toFloat();

    g.setColour (display);
    g.fillRoundedRectangle (r, 3.0f);

    auto header = r.removeFromTop (16.0f);
    g.setFont (LookAndFeelDeEsser::font (10.5f, true));
    auto fmt = [] (float v) { return v > -0.05f ? String ("0.0") : String (v, 1); };
    g.setColour (Colours::white.withAlpha (0.9f));
    g.drawText (fmt (textDb[0]), header.removeFromLeft (header.getWidth() * 0.5f), Justification::centred, false);
    g.drawText (fmt (textDb[1]), header, Justification::centred, false);

    auto bars = r.reduced (5.0f, 2.0f).withTrimmedBottom (12.0f);
    const auto w = (bars.getWidth() - 4.0f) * 0.5f;
    for (int i = 0; i < 2; ++i)
    {
        auto bar = bars.withWidth (w).translated ((w + 4.0f) * (float) i, 0.0f);
        g.setColour (track);
        g.fillRect (bar);
        const auto prop = jlimit (0.0f, 1.0f, -grDb[(size_t) i] / maxGrDb);
        g.setColour (red.brighter (0.2f));
        g.fillRect (bar.withHeight (bar.getHeight() * prop));
    }

    g.setColour (textDim);
    g.setFont (LookAndFeelDeEsser::font (9.0f));
    g.drawText ("GR dB", r.removeFromBottom (12.0f), Justification::centred, false);
}
