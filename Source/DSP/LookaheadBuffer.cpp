#include "LookaheadBuffer.h"
#include <algorithm>

void LookaheadBuffer::prepare (int numChannels, int maxDelaySamples)
{
    maxDelay = std::max (0, maxDelaySamples);
    size = maxDelay + 1;
    buffers.assign ((size_t) std::max (1, numChannels), std::vector<float> ((size_t) size, 0.0f));
    writePos = 0;
    delay = std::min (delay, maxDelay);
}

void LookaheadBuffer::reset() noexcept
{
    for (auto& b : buffers)
        std::fill (b.begin(), b.end(), 0.0f);
    writePos = 0;
}

void LookaheadBuffer::setDelay (int newDelaySamples) noexcept
{
    delay = std::clamp (newDelaySamples, 0, maxDelay);
}
