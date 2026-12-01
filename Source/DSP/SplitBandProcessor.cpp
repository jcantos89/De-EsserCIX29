#include "SplitBandProcessor.h"

void SplitBandProcessor::prepare (double sampleRate) noexcept
{
    sr = sampleRate;
    reset();
    setFrequencies (7000.0f, 14000.0f);
    setBell (9900.0f, 1.4f);
}

void SplitBandProcessor::reset() noexcept
{
    for (auto& s : xover) { s.lp1.reset(); s.lp2.reset(); s.hp1.reset(); s.hp2.reset(); }
    for (auto& s : bell)  s.reset();
    for (auto& s : det)   { s.hp1.reset(); s.hp2.reset(); s.lp.reset(); }
}

void SplitBandProcessor::setFrequencies (float lowHz, float highHz) noexcept
{
    crossCoeffs = SvfCoefficients::make (lowHz, sr);    // Butterworth (Q = 1/sqrt2) -> LR4 when cascaded
    highCoeffs  = SvfCoefficients::make (highHz, sr);
}

void SplitBandProcessor::killDenormals() noexcept
{
    for (auto& s : xover) { svfKillDenormal (s.lp1); svfKillDenormal (s.lp2); svfKillDenormal (s.hp1); svfKillDenormal (s.hp2); }
    for (auto& s : bell)  svfKillDenormal (s);
    for (auto& s : det)   { svfKillDenormal (s.hp1); svfKillDenormal (s.hp2); svfKillDenormal (s.lp); }
}

void SplitBandProcessor::setBell (float centreHz, float q) noexcept
{
    bellCoeffs = SvfCoefficients::make (centreHz, sr, q);
}
