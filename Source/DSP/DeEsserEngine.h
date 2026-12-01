#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "SplitBandProcessor.h"
#include "LookaheadBuffer.h"
#include <array>

/**
    The de-esser core. Runs at whatever rate it is prepared with (the processor keeps
    one instance per oversampling factor).

    Per sample:
      1. audio is pushed through the lookahead delay (detector is not delayed)
      2. the side-chain is band-filtered and fed into an RMS envelope follower
      3. channels are linked according to the stereo-link amount
      4. GR = -(env_dB - threshold) * (range / 24), soft-knee, clamped to -range
      5. GR is applied to the sibilance band only and the bands are recombined:
         - wide band: dynamic bell cut. Single Vocal centres it on the detected
           sibilance frequency (zero-crossing tracker on the band-limited side
           chain); Allround uses a broad bell across the whole (widened) range.
         - split band: LR4 crossover at fLow, only the high band is reduced.
      6. optional audition: output = what was removed
*/
class DeEsserEngine
{
public:
    static constexpr int maxChannels = SplitBandProcessor::maxChannels;

    enum class Mode     { singleVocal = 0, allround = 1 };
    enum class BandType { wide = 0, split = 1 };

    struct Parameters
    {
        float thresholdDb   = -12.0f;
        float rangeDb       = 12.0f;
        float freqLowHz     = 7000.0f;
        float freqHighHz    = 14000.0f;
        float stereoLink    = 1.0f;     // 0..1
        float attackMs      = 1.0f;
        float releaseMs     = 50.0f;
        float lookaheadMs   = 5.0f;
        Mode mode           = Mode::singleVocal;
        BandType bandType   = BandType::wide;
        bool audition       = false;
        bool bypassed       = false;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels, float maxLookaheadMs);
    void reset() noexcept;

    /** Lookahead delay in samples at *this* engine's rate. The processor computes it so
        the latency is an exact multiple of the oversampling factor. */
    void setParameters (const Parameters& p, int lookaheadSamples) noexcept;

    /**
        Processes audio in place.
        @param audio         numChannels audio channels (modified in place)
        @param detector      side-chain channels (may alias audio; it is always read
                             before the same sample is written)
        @param detDbOut      optional, per sample: max detector level in dB
        @param grDbOut       optional, per sample: min gain change in dB (<= 0)
    */
    void process (float* const* audio, int numChannels,
                  const float* const* detector, int numDetectorChannels,
                  int numSamples, float* detDbOut, float* grDbOut) noexcept;

    /** Lowest gain (most reduction, dB <= 0) per channel since the last call. */
    float getAndResetMaxGainReductionDb (int channel) noexcept;

    double getSampleRate() const noexcept { return sampleRate; }

    /** Current centre of the wide-band bell (the detected sibilance frequency in
        Single Vocal mode). */
    float getBellCentreHz() const noexcept { return bellCentre; }

private:
    void updateTimeConstants() noexcept;
    void updateFilters (float lo, float hi) noexcept;

    double sampleRate = 44100.0;
    int numPrepared = 2;

    Parameters params;
    SplitBandProcessor bands;
    LookaheadBuffer lookahead;

    juce::SmoothedValue<float> threshold, range, wet;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowFreq, highFreq;
    float lastLo = 0.0f, lastHi = 0.0f;

    // wide band bell + sibilance frequency tracker
    void updateBell (float lo, float hi, int numSamplesElapsed) noexcept;
    float bellCentre = 9900.0f, lastBellCentre = 0.0f, lastBellQ = 0.0f;
    float trackedHz = 9900.0f;
    int lastTrackSign = 0;
    int zeroCrossings = 0, trackSamples = 0, trackWindow = 128;
    float bellSmoothCoeff = 0.0f;

    float attackCoeff = 0.0f, releaseCoeff = 0.0f, gainSmoothCoeff = 0.0f;
    float ratioScale = 1.0f, kneeDb = 2.0f;

    std::array<float, maxChannels> envelope {};      // mean-square
    std::array<float, maxChannels> gainDb {};        // smoothed gain change
    std::array<float, maxChannels> maxGr {};         // for meters
    bool needsReset = true;
};
