#include "LevelAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace stu
{
namespace
{
    constexpr float silence = MeterValues::silenceDb;

    float powerToDb (double meanSquare) noexcept
    {
        return meanSquare > 1.0e-10 ? (float) (10.0 * std::log10 (meanSquare)) : silence;
    }

    float amplitudeToDb (float amplitude) noexcept
    {
        return amplitude > 1.0e-5f ? 20.0f * std::log10 (amplitude) : silence;
    }

    float meanSquareToLufs (double meanSquare) noexcept
    {
        // BS.1770: L = -0.691 + 10 log10 (sum of channel mean squares), L and R weight 1.0
        return meanSquare > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (meanSquare)) : silence;
    }
}

LevelAnalyzer::LevelAnalyzer()
{
    prepare (48000.0);
}

void LevelAnalyzer::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    segmentLength = std::max (1, (int) std::lround (sampleRate * segmentSeconds));

    const double dt = segmentLength / sampleRate;
    attackCoeff  = (float) (1.0 - std::exp (-dt / 0.050));   // ~50 ms
    releaseCoeff = (float) (1.0 - std::exp (-dt / 0.300));   // ~300 ms
    panCoeff     = (float) (1.0 - std::exp (-dt / 0.150));   // pan/width/correlation: same speed both ways
    peakHoldSegments   = (int) std::ceil (1.5 / dt);          // hold peaks for 1.5 s...
    peakFallPerSegment = (float) (20.0 * dt);                 // ...then fall at 20 dB per second

    kLeft.prepare (sampleRate);
    kRight.prepare (sampleRate);
    reset();
}

void LevelAnalyzer::reset() noexcept
{
    kLeft.reset();
    kRight.reset();
    current = {};
    currentPeak[0] = currentPeak[1] = 0.0f;
    segmentPosition = 0;
    ring.fill ({});
    writeIndex = 0;
    segmentsFilled = 0;
    segmentCount = 0;
    clearIntegrated();
    clearPeaks();

    const auto sequence = values.sequence;
    values = {};
    values.sequence = sequence + 1;
    readings.publish (values);
}

void LevelAnalyzer::clearIntegrated() noexcept
{
    histogramEnergy.fill (0.0);
    histogramCount.fill (0);
    gatedEnergyTotal = 0.0;
    gatedBlockTotal = 0;
    values.integratedLufs = silence;
}

void LevelAnalyzer::clearPeaks() noexcept
{
    clippedSinceReset = false;
    values.clipped = false;
    currentPeak[0] = currentPeak[1] = 0.0f;   // forget the part of the current 20 ms already seen

    for (int ch = 0; ch < 2; ++ch)
    {
        values.peakHoldDb[ch] = silence;
        peakHoldCountdown[ch] = 0;
    }
}

//==============================================================================
void LevelAnalyzer::process (const float* left, const float* right, int numSamples,
                             float gainLeft, float gainRight) noexcept
{
    if (integratedResetRequested.exchange (false, std::memory_order_acq_rel))
        clearIntegrated();

    if (peakResetRequested.exchange (false, std::memory_order_acq_rel))
        clearPeaks();

    if (left == nullptr || numSamples <= 0)
        return;

    if (right == nullptr)
        right = left;

    const double gl = gainLeft, gr = gainRight;
    int done = 0;

    while (done < numSamples)
    {
        const int todo = std::min (numSamples - done, segmentLength - segmentPosition);
        const float* l = left + done;
        const float* r = right + done;

        // Local copies so the compiler can keep everything in registers.
        double kSum = current.kSum, l2 = current.l2, r2 = current.r2, lr = current.lr;
        float peakL = currentPeak[0], peakR = currentPeak[1];

        for (int i = 0; i < todo; ++i)
        {
            const float rawL = l[i], rawR = r[i];

            // Peak and clipping: on the real output samples.
            peakL = std::max (peakL, std::abs (rawL));
            peakR = std::max (peakR, std::abs (rawR));

            const double x = rawL * gl;
            const double y = rawR * gr;
            l2 += x * x;
            r2 += y * y;
            lr += x * y;

            const double kx = kLeft.process (x);
            const double ky = kRight.process (y);
            kSum += kx * kx + ky * ky;
        }

        current.kSum = kSum; current.l2 = l2; current.r2 = r2; current.lr = lr;
        currentPeak[0] = peakL; currentPeak[1] = peakR;

        done += todo;
        segmentPosition += todo;

        if (segmentPosition >= segmentLength)
        {
            finishSegment();
            segmentPosition = 0;
        }
    }
}

//==============================================================================
float LevelAnalyzer::smooth (float currentValue, float target, float up, float down) noexcept
{
    return currentValue + (target > currentValue ? up : down) * (target - currentValue);
}

void LevelAnalyzer::finishSegment() noexcept
{
    ring[(size_t) writeIndex] = current;
    writeIndex = (writeIndex + 1) % ringSize;
    segmentsFilled = std::min (segmentsFilled + 1, ringSize);
    ++segmentCount;

    // --- Peaks, peak hold and clipping ------------------------------------------
    for (int ch = 0; ch < 2; ++ch)
    {
        const float peak = currentPeak[ch];

        if (peak >= 1.0f)
            clippedSinceReset = true;

        const float peakDb = amplitudeToDb (peak);
        values.peakDb[ch] = peakDb;

        if (peakDb >= values.peakHoldDb[ch])
        {
            values.peakHoldDb[ch] = peakDb;
            peakHoldCountdown[ch] = peakHoldSegments;
        }
        else if (peakHoldCountdown[ch] > 0)
        {
            --peakHoldCountdown[ch];
        }
        else
        {
            values.peakHoldDb[ch] = std::max (peakDb, values.peakHoldDb[ch] - peakFallPerSegment);
        }
    }

    values.clipped = clippedSinceReset;

    // --- Window totals (one pass over the ring) ---------------------------------
    Segment rmsTotal, momentaryTotal, shortTermTotal;
    const int available = segmentsFilled;

    for (int j = 0; j < available; ++j)
    {
        const auto& s = ring[(size_t) ((writeIndex - 1 - j + ringSize) % ringSize)];

        shortTermTotal.kSum += s.kSum;

        if (j < momentarySegments)
            momentaryTotal.kSum += s.kSum;

        if (j < rmsSegments)
        {
            rmsTotal.l2 += s.l2;
            rmsTotal.r2 += s.r2;
            rmsTotal.lr += s.lr;
        }
    }

    const double len = segmentLength;
    const int momentaryCount = std::min (available, momentarySegments);
    const int shortTermCount = std::min (available, shortTermSegments);
    const int rmsCount       = std::min (available, rmsSegments);

    const double momentaryMeanSquare = momentaryTotal.kSum / (momentaryCount * len);
    values.momentaryLufs = meanSquareToLufs (momentaryMeanSquare);
    values.shortTermLufs = meanSquareToLufs (shortTermTotal.kSum / (shortTermCount * len));

    // --- Integrated loudness: a 400 ms gating block every 100 ms -----------------
    if (available >= momentarySegments && segmentCount % gateStepSegments == 0)
    {
        addGatingBlock (momentaryMeanSquare);
        values.integratedLufs = computeIntegrated();
    }

    // --- RMS, pan, width, correlation (300 ms) -----------------------------------
    const double meanL = rmsTotal.l2 / (rmsCount * len);
    const double meanR = rmsTotal.r2 / (rmsCount * len);
    values.rmsDb[0] = powerToDb (meanL);
    values.rmsDb[1] = powerToDb (meanR);

    const double loudest = std::max (meanL, meanR);
    constexpr double quietPower = 1.0e-6;   // quietThresholdDb (-60 dBFS) as a mean square

    if (loudest > quietPower)   // otherwise keep the last values (no jumping around when quiet)
    {
        // Pan: angle of the (left, right) amplitude pair. Centre = 0, one side only = +-1.
        // For a mono source panned with a constant-power law this reads the knob position exactly.
        constexpr double pi = 3.14159265358979323846;
        const double angle = std::atan2 (std::sqrt (meanR), std::sqrt (meanL));   // 0 .. pi/2
        values.pan = (float) std::clamp (angle * 4.0 / pi - 1.0, -1.0, 1.0);

        // Correlation; a signal on one side only counts as a mono source (+1).
        const double quieter = std::min (meanL, meanR);

        if (quieter > loudest * 1.0e-6)
            values.correlation = (float) std::clamp ((rmsTotal.lr / (rmsCount * len)) / std::sqrt (meanL * meanR), -1.0, 1.0);
        else
            values.correlation = 1.0f;

        // Width from mid/side energy after matching the two sides' levels (so panning
        // a mono source doesn't count as width): side / (mid + side) = (1 - corr) / 2.
        // Scaled so mono = 0 and uncorrelated (or wider) = 1.
        values.width = std::clamp (1.0f - values.correlation, 0.0f, 1.0f);
    }

    // --- Smoothed display values -----------------------------------------------
    for (int ch = 0; ch < 2; ++ch)
    {
        values.displayPeakDb[ch] = smooth (values.displayPeakDb[ch], values.peakDb[ch], attackCoeff, releaseCoeff);
        values.displayRmsDb[ch]  = smooth (values.displayRmsDb[ch],  values.rmsDb[ch],  attackCoeff, releaseCoeff);
    }

    values.displayMomentaryLufs = smooth (values.displayMomentaryLufs, values.momentaryLufs, attackCoeff, releaseCoeff);
    values.displayShortTermLufs = smooth (values.displayShortTermLufs, values.shortTermLufs, attackCoeff, releaseCoeff);
    values.displayPan           = smooth (values.displayPan,           values.pan,           panCoeff, panCoeff);
    values.displayWidth         = smooth (values.displayWidth,         values.width,         panCoeff, panCoeff);
    values.displayCorrelation   = smooth (values.displayCorrelation,   values.correlation,   panCoeff, panCoeff);

    ++values.sequence;
    readings.publish (values);

    current = {};
    currentPeak[0] = currentPeak[1] = 0.0f;
}

//==============================================================================
void LevelAnalyzer::addGatingBlock (double meanSquare) noexcept
{
    const float loudness = meanSquareToLufs (meanSquare);

    if (loudness <= histogramMinLufs)   // absolute gate: -70 LUFS
        return;

    const int bin = std::clamp ((int) ((loudness - histogramMinLufs) / histogramStepLu), 0, histogramBins - 1);
    histogramEnergy[(size_t) bin] += meanSquare;
    ++histogramCount[(size_t) bin];
    gatedEnergyTotal += meanSquare;
    ++gatedBlockTotal;
}

float LevelAnalyzer::computeIntegrated() const noexcept
{
    if (gatedBlockTotal == 0)
        return silence;

    // Relative gate: 10 LU below the loudness of all blocks above the absolute gate.
    const float relativeGate = meanSquareToLufs (gatedEnergyTotal / (double) gatedBlockTotal) - 10.0f;
    const int firstBin = std::clamp ((int) std::ceil ((relativeGate - histogramMinLufs) / histogramStepLu - 0.5f),
                                     0, histogramBins);

    double energy = 0.0;
    std::uint64_t count = 0;

    for (int b = firstBin; b < histogramBins; ++b)
    {
        energy += histogramEnergy[(size_t) b];
        count  += histogramCount[(size_t) b];
    }

    return count > 0 ? meanSquareToLufs (energy / (double) count) : silence;
}
}
