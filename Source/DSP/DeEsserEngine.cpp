#include "DeEsserEngine.h"
#include <cmath>

namespace
{
    constexpr int controlRate = 16;       // samples between filter-coefficient updates
    constexpr float minPower  = 1.0e-12f;

    inline float onePoleCoeff (double timeMs, double sr) noexcept
    {
        const auto samples = juce::jmax (1.0e-3, timeMs * 0.001 * sr);
        return (float) (1.0 - std::exp (-1.0 / samples));
    }

    /** Effective band edges for each mode. */
    inline void effectiveBand (DeEsserEngine::Mode mode, float fLow, float fHigh, float& lo, float& hi) noexcept
    {
        hi = juce::jmax (fHigh, fLow * 1.2f);  // keep the band at least ~1/4 octave wide
        lo = fLow;

        if (mode == DeEsserEngine::Mode::allround)
        {
            lo *= 0.8f;   // wider treatment: roughly 4..12 kHz+ instead of 5..9 kHz
            hi *= 1.25f;
        }
    }
}

void DeEsserEngine::prepare (double newSampleRate, int /*maxBlockSize*/, int numChannels, float maxLookaheadMs)
{
    sampleRate  = newSampleRate;
    numPrepared = juce::jlimit (1, maxChannels, numChannels);

    bands.prepare (sampleRate);
    lookahead.prepare (maxChannels, (int) std::ceil (maxLookaheadMs * 0.001 * sampleRate) + 4);

    threshold.reset (sampleRate, 0.02);
    range.reset (sampleRate, 0.02);
    wet.reset (sampleRate, 0.02);
    lowFreq.reset (sampleRate, 0.05);
    highFreq.reset (sampleRate, 0.05);

    gainSmoothCoeff = onePoleCoeff (0.3, sampleRate);
    bellSmoothCoeff = onePoleCoeff (8.0, sampleRate / controlRate);   // ~8 ms glide of the bell centre
    trackWindow     = juce::jmax (16, (int) std::round (0.003 * sampleRate)); // 3 ms ZCR window
    updateTimeConstants();
    reset();
}

void DeEsserEngine::reset() noexcept
{
    bands.reset();
    lookahead.reset();
    envelope.fill (0.0f);
    gainDb.fill (0.0f);
    maxGr.fill (0.0f);
    zeroCrossings = trackSamples = 0;
    lastTrackSign = 0;
    needsReset = true;
}

void DeEsserEngine::updateTimeConstants() noexcept
{
    const bool allround = params.mode == Mode::allround;
    attackCoeff  = onePoleCoeff (params.attackMs, sampleRate);
    releaseCoeff = onePoleCoeff (params.releaseMs * (allround ? 1.5 : 1.0), sampleRate);
    ratioScale   = allround ? 0.5f : 1.0f;   // gentler ratio for full mixes
    kneeDb       = allround ? 6.0f : 2.0f;
}

void DeEsserEngine::updateFilters (float lo, float hi) noexcept
{
    if (! juce::exactlyEqual (lo, lastLo) || ! juce::exactlyEqual (hi, lastHi))
    {
        bands.setFrequencies (lo, hi);
        lastLo = lo;
        lastHi = hi;
    }
}

void DeEsserEngine::updateBell (float lo, float hi, int elapsed) noexcept
{
    float target, q;

    if (params.mode == Mode::singleVocal)
    {
        // focused bell on the detected sibilance frequency
        target = juce::jlimit (lo, hi, trackedHz);
        q = 1.4f;
    }
    else
    {
        // broad bell across the whole (widened) band
        target = std::sqrt (lo * hi);
        q = juce::jlimit (0.5f, 3.0f, target / juce::jmax (1.0f, hi - lo));
    }

    if (elapsed <= 0)
        bellCentre = target;
    else
        bellCentre += bellSmoothCoeff * (target - bellCentre);

    if (std::abs (bellCentre - lastBellCentre) > 0.5f || ! juce::exactlyEqual (q, lastBellQ))
    {
        bands.setBell (bellCentre, q);
        lastBellCentre = bellCentre;
        lastBellQ = q;
    }
}

void DeEsserEngine::setParameters (const Parameters& p, int lookaheadSamples) noexcept
{
    const bool timingChanged = ! juce::exactlyEqual (p.attackMs, params.attackMs)
                            || ! juce::exactlyEqual (p.releaseMs, params.releaseMs)
                            || p.mode != params.mode;
    params = p;

    if (timingChanged)
        updateTimeConstants();

    float lo, hi;
    effectiveBand (p.mode, p.freqLowHz, p.freqHighHz, lo, hi);

    if (needsReset)
    {
        threshold.setCurrentAndTargetValue (p.thresholdDb);
        range.setCurrentAndTargetValue (p.rangeDb);
        wet.setCurrentAndTargetValue (p.bypassed ? 0.0f : 1.0f);
        lowFreq.setCurrentAndTargetValue (lo);
        highFreq.setCurrentAndTargetValue (hi);
        lastLo = lastHi = 0.0f;
        updateFilters (lo, hi);
        trackedHz = std::sqrt (lo * hi);
        lastBellCentre = lastBellQ = 0.0f;
        updateBell (lo, hi, 0);
        needsReset = false;
    }
    else
    {
        threshold.setTargetValue (p.thresholdDb);
        range.setTargetValue (p.rangeDb);
        wet.setTargetValue (p.bypassed ? 0.0f : 1.0f);
        lowFreq.setTargetValue (lo);
        highFreq.setTargetValue (hi);
    }

    lookahead.setDelay (lookaheadSamples);
}

float DeEsserEngine::getAndResetMaxGainReductionDb (int channel) noexcept
{
    const auto c = (size_t) juce::jlimit (0, maxChannels - 1, channel);
    const auto v = maxGr[c];
    maxGr[c] = 0.0f;
    return v;
}

void DeEsserEngine::process (float* const* audio, int numChannels,
                             const float* const* detector, int numDetectorChannels,
                             int numSamples, float* detDbOut, float* grDbOut) noexcept
{
    numChannels = juce::jlimit (0, maxChannels, juce::jmin (numChannels, numPrepared));
    if (numChannels == 0 || numSamples <= 0)
        return;

    const bool haveDetector = detector != nullptr && numDetectorChannels > 0;
    const bool split    = params.bandType == BandType::split;
    const bool audition = params.audition;
    const float link    = juce::jlimit (0.0f, 1.0f, params.stereoLink);

    std::array<float, maxChannels> detIn {};

    for (int start = 0; start < numSamples; start += controlRate)
    {
        const int end = juce::jmin (numSamples, start + controlRate);

        const auto n = end - start;
        if (lowFreq.isSmoothing() || highFreq.isSmoothing())
            updateFilters (lowFreq.skip (n), highFreq.skip (n));

        if (! split)
            updateBell (lastLo, lastHi, n);

        for (int i = start; i < end; ++i)
        {
            const float thr      = threshold.getNextValue();
            const float rangeDb  = range.getNextValue();
            const float wetAmt   = wet.getNextValue();
            const float slope    = (rangeDb / 24.0f) * ratioScale;

            // ---- 1. read side chain (before audio is written: buffers may alias) ----
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto dch = haveDetector ? juce::jmin (ch, numDetectorChannels - 1) : -1;
                detIn[(size_t) ch] = dch >= 0 ? detector[dch][i] : audio[ch][i];
            }

            // ---- 2. band-limited RMS envelope ----
            float linkedEnv = 0.0f, bandSum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto d = bands.detector (ch, detIn[(size_t) ch]);
                bandSum += d;
                const auto p = d * d;
                auto& env = envelope[(size_t) ch];
                env += (p > env ? attackCoeff : releaseCoeff) * (p - env);
                linkedEnv = juce::jmax (linkedEnv, env);
            }

            // ---- sibilance frequency tracking (zero-crossing rate with hysteresis) ----
            constexpr float hysteresis = 1.0e-4f;
            if ((bandSum > hysteresis && lastTrackSign <= 0) || (bandSum < -hysteresis && lastTrackSign >= 0))
            {
                if (lastTrackSign != 0) ++zeroCrossings;
                lastTrackSign = bandSum > 0.0f ? 1 : -1;
            }
            if (++trackSamples >= trackWindow)
            {
                // only follow the frequency while sibilance is actually present
                const auto levelDb = 10.0f * std::log10 (linkedEnv + minPower) + 3.0103f;
                if (levelDb > thr - 6.0f && zeroCrossings > 0)
                {
                    const auto estimate = (float) (zeroCrossings * sampleRate / (2.0 * trackSamples));
                    trackedHz += 0.35f * (estimate - trackedHz);
                }
                zeroCrossings = trackSamples = 0;
            }

            float detMax = -120.0f, grMin = 0.0f;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                // ---- 3. stereo link ----
                const auto own = envelope[(size_t) ch];
                const auto env = own + link * (linkedEnv - own);
                // +3.01 dB: a full-scale sine reads 0 dB RMS (AES-17 style)
                const auto envDb = 10.0f * std::log10 (env + minPower) + 3.0103f;
                detMax = juce::jmax (detMax, envDb);

                // ---- 4. gain computer (soft knee) ----
                const auto over = envDb - thr;
                float target = 0.0f;
                if (2.0f * over <= -kneeDb)
                    target = 0.0f;
                else if (2.0f * std::abs (over) < kneeDb)
                    target = -slope * (over + 0.5f * kneeDb) * (over + 0.5f * kneeDb) / (2.0f * kneeDb);
                else
                    target = -slope * over;
                target = juce::jmax (target, -rangeDb);

                auto& g = gainDb[(size_t) ch];
                g += gainSmoothCoeff * (target - g);
                const auto gDb   = g * wetAmt;
                const auto gain  = juce::Decibels::decibelsToGain (gDb, -100.0f);
                grMin = juce::jmin (grMin, gDb);
                maxGr[(size_t) ch] = juce::jmin (maxGr[(size_t) ch], gDb);

                // ---- 5. apply to the sibilance band only ----
                const auto x = lookahead.process (ch, audio[ch][i]);
                float y, reference;

                if (split)
                {
                    float low, high;
                    bands.splitLR4 (ch, x, low, high);
                    reference = low + high;          // all-passed dry signal
                    y = low + gain * high;
                }
                else
                {
                    const auto band = bands.bellBand (ch, x);
                    reference = x;
                    y = x + (gain - 1.0f) * band;    // dynamic bell: exactly 'gain' at the centre
                }

                // ---- 6. audition: hear only what is removed ----
                audio[ch][i] = audition ? (reference - y) : y;
            }

            lookahead.advance();

            if (detDbOut != nullptr) detDbOut[i] = detMax;
            if (grDbOut  != nullptr) grDbOut[i]  = grMin;
        }
    }

    for (auto& e : envelope)
        if (e < minPower) e = 0.0f;

    bands.killDenormals();
}
