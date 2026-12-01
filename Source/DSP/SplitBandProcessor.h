#pragma once

#include "SvfFilter.h"
#include <array>
#include <cstddef>

/**
    Band-splitting helpers used by the de-esser.

    - Linkwitz-Riley 4th-order crossover (LR4 = two cascaded 2nd-order Butterworth
      sections per side). low + high sums to a 2nd-order all-pass: flat magnitude.
    - A dynamic bell (wide band): band = k * bp of a state-variable band-pass, which
      has unity gain and zero phase at its centre, so out = x + (g - 1) * band is a
      peaking cut of exactly g at the centre frequency and an exact passthrough at
      g = 1.
    - The detector filter: 4th-order high-pass @ fLow followed by a 2nd-order low-pass
      @ fHigh, so the side chain only "hears" the sibilance region.
*/
class SplitBandProcessor
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Recalculates coefficients; cheap enough to call every few samples. */
    void setFrequencies (float lowHz, float highHz) noexcept;

    /** Linkwitz-Riley 4 split at the low frequency. */
    inline void splitLR4 (int ch, float x, float& low, float& high) noexcept
    {
        auto& s = xover[(std::size_t) ch];
        low  = s.lp2.lowpass  (crossCoeffs, s.lp1.lowpass  (crossCoeffs, x));
        high = s.hp2.highpass (crossCoeffs, s.hp1.highpass (crossCoeffs, x));
    }

    /** Sets the bell (wide band) centre frequency and Q. */
    void setBell (float centreHz, float q) noexcept;

    /** Normalised band-pass around the bell centre: unity gain, zero phase at centre. */
    inline float bellBand (int ch, float x) noexcept
    {
        float lp, bp, hp;
        bell[(std::size_t) ch].tick (bellCoeffs, x, lp, bp, hp);
        return bellCoeffs.k * bp;
    }

    /** Detector (side-chain) filter. */
    inline float detector (int ch, float x) noexcept
    {
        auto& s = det[(std::size_t) ch];
        const auto hp = s.hp2.highpass (crossCoeffs, s.hp1.highpass (crossCoeffs, x));
        return s.lp.lowpass (highCoeffs, hp);
    }

    void killDenormals() noexcept;

private:
    struct CrossoverState { SvfState lp1, lp2, hp1, hp2; };
        struct DetectorState  { SvfState hp1, hp2, lp; };

    double sr = 44100.0;
    SvfCoefficients crossCoeffs, highCoeffs, bellCoeffs;

    std::array<CrossoverState, maxChannels> xover {};
    std::array<SvfState, maxChannels>       bell {};
    std::array<DetectorState, maxChannels>  det {};
};
