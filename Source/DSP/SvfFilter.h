#pragma once

#include <cmath>
#include <cstddef>

/**
    Topology-preserving-transform state-variable filter (Zavalishin / Simper).
    Written from scratch: stable under coefficient modulation, which matters because
    the band frequencies are smoothed while audio is running.
*/
struct SvfCoefficients
{
    float g = 0.0f, k = 1.41421356f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;

    static SvfCoefficients make (double cutoffHz, double sampleRate, double q = 0.70710678118654752)
    {
        SvfCoefficients c;
        const auto nyquistSafe = 0.49 * sampleRate;
        const auto fc = cutoffHz < 10.0 ? 10.0 : (cutoffHz > nyquistSafe ? nyquistSafe : cutoffHz);
        const auto g = std::tan (3.14159265358979323846 * fc / sampleRate);
        const auto k = 1.0 / q;
        const auto a1 = 1.0 / (1.0 + g * (g + k));
        c.g  = (float) g;
        c.k  = (float) k;
        c.a1 = (float) a1;
        c.a2 = (float) (g * a1);
        c.a3 = (float) (g * g * a1);
        return c;
    }
};

struct SvfState
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    /** One tick; returns all three responses. */
    inline void tick (const SvfCoefficients& c, float v0, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = v0 - c.k * v1 - v2;
    }

    inline float lowpass (const SvfCoefficients& c, float x) noexcept
    {
        float lp, bp, hp;
        tick (c, x, lp, bp, hp);
        return lp;
    }

    inline float highpass (const SvfCoefficients& c, float x) noexcept
    {
        float lp, bp, hp;
        tick (c, x, lp, bp, hp);
        return hp;
    }

};

/** Flushes tiny values to zero so filter states never go denormal. */
inline void svfKillDenormal (SvfState& s) noexcept
{
    if (std::abs (s.ic1) < 1.0e-15f) s.ic1 = 0.0f;
    if (std::abs (s.ic2) < 1.0e-15f) s.ic2 = 0.0f;
}
