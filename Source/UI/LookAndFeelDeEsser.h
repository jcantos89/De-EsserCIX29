#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace DeEsserColours
{
    inline const juce::Colour background   { 0xff1e1e1e };
    inline const juce::Colour panel        { 0xff262626 };
    inline const juce::Colour panelEdge    { 0xff313131 };
    inline const juce::Colour display      { 0xff121212 };
    inline const juce::Colour track        { 0xff333333 };
    inline const juce::Colour accent       { 0xffffb300 };   // knob fill / yellow toggles
    inline const juce::Colour thresholdLine{ 0xffffd700 };
    inline const juce::Colour red          { 0xffc62828 };
    inline const juce::Colour wave         { 0xff4caf50 };
    inline const juce::Colour waveHot      { 0xffc6ff00 };
    inline const juce::Colour text         { 0xffcccccc };
    inline const juce::Colour textDim      { 0xff8a8a8a };
    inline const juce::Colour buttonOff    { 0xff3a3a3a };
    inline const juce::Colour meterGreen   { 0xff4caf50 };
    inline const juce::Colour meterYellow  { 0xffffd700 };
    inline const juce::Colour meterRed     { 0xffe53935 };
}

/**
    Dark theme with yellow/orange accents.

    Component properties understood by this LookAndFeel:
      Slider       "valueLabel"  (bool)   draw only the value text (drag-to-edit label)
      Slider       "valueInside" (bool)   print the value in the middle of the knob
      ToggleButton "accent"      (int ARGB) colour of the selected state (default yellow)
      any          "learnArmed"  (bool)   outline while MIDI learn is waiting for a CC
*/
class LookAndFeelDeEsser : public juce::LookAndFeel_V4
{
public:
    LookAndFeelDeEsser();

    static juce::Font font (float height, bool bold = false);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    /** Horizontal meter used by JUCE's own components (level 0..1). */
    void drawLevelMeter (juce::Graphics&, int width, int height, float level) override;

    /** The vertical peak meter used by LevelMeter (0 dB .. -42 dB, with peak hold). */
    void drawVerticalPeakMeter (juce::Graphics&, juce::Rectangle<float> bounds,
                                float levelDb, float holdDb, float minDb) const;

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getPopupMenuFont() override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

    // ---- icons ----
    static juce::Path gearIcon();
    static juce::Path headphoneIcon();
    static juce::Path powerIcon();
};
