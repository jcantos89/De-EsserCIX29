#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "LookAndFeelDeEsser.h"

/**
    Scrolling display of the input signal (rectified, dB scale, -42..0 dB).
    - green: input peak level
    - yellow-green: moments where the sibilance detector is above threshold
    - yellow line: threshold (drag it to change the threshold)
    - optional: detector level trace and gain-reduction curve (DISPLAY menu)
    Data arrives from the audio thread through a lock-free FIFO.
*/
class WaveformDisplay : public juce::Component,
                        private juce::Timer
{
public:
    static constexpr float minDb = -42.0f;

    explicit WaveformDisplay (DeEsserAudioProcessor&);
    ~WaveformDisplay() override;

    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    void setShowDetector (bool b)       { showDetector = b; repaint(); }
    void setShowGainReduction (bool b)  { showGainReduction = b; repaint(); }
    void setFrozen (bool b)             { frozen = b; repaint(); }
    bool getShowDetector() const        { return showDetector; }
    bool getShowGainReduction() const   { return showGainReduction; }
    bool isFrozen() const               { return frozen; }

private:
    void timerCallback() override;
    float dbToY (float db, juce::Rectangle<float> area) const;
    float yToDb (float y, juce::Rectangle<float> area) const;
    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (1.0f, 4.0f); }
    bool isNearThresholdLine (float y) const;

    DeEsserAudioProcessor& processor;
    juce::RangedAudioParameter* thresholdParam = nullptr;

    static constexpr int historySize = 2048;
    std::vector<WaveFrame> history;
    int writeIndex = 0;

    bool showDetector = true, showGainReduction = true, frozen = false;
    bool draggingThreshold = false, hoverThreshold = false;
};
