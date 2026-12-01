#pragma once

#include <cstddef>
#include <vector>

/**
    Multi-channel circular delay line. The audio path is delayed by the lookahead
    time while the detector sees the undelayed signal, so gain reduction can start
    before the sibilant arrives.
*/
class LookaheadBuffer
{
public:
    void prepare (int numChannels, int maxDelaySamples);
    void reset() noexcept;

    /** Delay in samples, clamped to [0, maxDelay]. */
    void setDelay (int newDelaySamples) noexcept;
    int  getDelay() const noexcept { return delay; }

    /** Pushes one sample and returns the sample delayed by getDelay(). Call once per
        channel per sample, then call advance(). */
    inline float process (int channel, float input) noexcept
    {
        auto* data = buffers[(std::size_t) channel].data();
        data[writePos] = input;
        auto readPos = writePos - delay;
        if (readPos < 0) readPos += size;
        return data[readPos];
    }

    inline void advance() noexcept
    {
        if (++writePos >= size)
            writePos = 0;
    }

private:
    std::vector<std::vector<float>> buffers;
    int size = 1, writePos = 0, delay = 0, maxDelay = 0;
};
