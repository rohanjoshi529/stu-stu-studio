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
    truePeak[0].prepare (sampleRate);
    truePeak[1].prepare (sampleRate);
    reset();
}

void LevelAnalyzer::reset() noexcept
{
    kLeft.reset();
    kRight.reset();
    truePeak[0].reset();
    truePeak[1].reset();
    current = {};
    currentPeak[0] = currentPeak[1] = 0.0f;
    currentTruePeak[0] = currentTruePeak[1] = 0.0f;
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

    // The loudness-range and true-peak maximum belong to the same "since reset" measurement.
    rangeHistogram.clear();
    rangeSettle = shortTermSegments;
    values.loudnessRange = 0.0f;
    clearTruePeaks();
}

void LevelAnalyzer::clearTruePeaks() noexcept
{
    currentTruePeak[0] = currentTruePeak[1] = 0.0f;
    truePeakSettle = TruePeakDetector::tapsPerPhase;
    values.truePeakMaxDb = silence;
}

void LevelAnalyzer::setFullMixAnalysis (bool shouldBeEnabled) noexcept
{
    if (shouldBeEnabled == fullMixAnalysis)
        return;

    fullMixAnalysis = shouldBeEnabled;
    truePeak[0].reset();
    truePeak[1].reset();
    currentTruePeak[0] = currentTruePeak[1] = 0.0f;
    values.truePeakDb[0] = values.truePeakDb[1] = silence;
    values.truePeakMaxDb = silence;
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
        double kL = current.kL, kR = current.kR, l2 = current.l2, r2 = current.r2, lr = current.lr;
        float peakL = currentPeak[0], peakR = currentPeak[1];

        if (fullMixAnalysis)
        {
            float tpL = currentTruePeak[0], tpR = currentTruePeak[1];

            for (int i = 0; i < todo; ++i)
            {
                const float a = truePeak[0].processSample (l[i]);
                const float b = truePeak[1].processSample (r[i]);

                if (truePeakSettle > 0)
                {
                    --truePeakSettle;
                    continue;
                }

                tpL = std::max (tpL, a);
                tpR = std::max (tpR, b);
            }

            currentTruePeak[0] = tpL;
            currentTruePeak[1] = tpR;
        }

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
            kL += kx * kx;
            kR += ky * ky;
        }

        current.kL = kL; current.kR = kR; current.l2 = l2; current.r2 = r2; current.lr = lr;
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

    // --- True peak (dBTP) ------------------------------------------------------------
    if (fullMixAnalysis)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            values.truePeakDb[ch] = amplitudeToDb (currentTruePeak[ch]);
            values.truePeakMaxDb = std::max (values.truePeakMaxDb, values.truePeakDb[ch]);
            currentTruePeak[ch] = 0.0f;
        }
    }

    // --- Window totals (one pass over the ring) ---------------------------------
    Segment rmsTotal, momentaryTotal, shortTermTotal;
    const int available = segmentsFilled;

    for (int j = 0; j < available; ++j)
    {
        const auto& s = ring[(size_t) ((writeIndex - 1 - j + ringSize) % ringSize)];

        shortTermTotal.kL += s.kL;
        shortTermTotal.kR += s.kR;

        if (j < momentarySegments)
        {
            momentaryTotal.kL += s.kL;
            momentaryTotal.kR += s.kR;
        }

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

    const double momentaryMeanSquare = (momentaryTotal.kL + momentaryTotal.kR) / (momentaryCount * len);
    const double shortTermMeanSquare = (shortTermTotal.kL + shortTermTotal.kR) / (shortTermCount * len);
    values.momentaryLufs = meanSquareToLufs (momentaryMeanSquare);
    values.shortTermLufs = meanSquareToLufs (shortTermMeanSquare);

    // --- Loudness range: a short-term value every 100 ms once the 3 s window is full
    if (rangeSettle > 0)
        --rangeSettle;

    if (fullMixAnalysis && available >= shortTermSegments && rangeSettle == 0 && segmentCount % gateStepSegments == 0)
    {
        rangeHistogram.add (shortTermMeanSquare);
        values.loudnessRange = rangeHistogram.range();
    }

    // --- Overall balance: right vs left loudness over the short-term window --------
    if (shortTermMeanSquare > 1.0e-6)   // about -60 LUFS; below that keep the last value
    {
        constexpr double floor = 1.0e-12;
        values.balanceDb = (float) std::clamp (10.0 * std::log10 (std::max (shortTermTotal.kR, floor)
                                                                   / std::max (shortTermTotal.kL, floor)),
                                               -60.0, 60.0);
    }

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
    values.displayBalanceDb     = smooth (values.displayBalanceDb,     values.balanceDb,     panCoeff, panCoeff);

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

//==============================================================================
void LevelAnalyzer::RangeHistogram::clear() noexcept
{
    energy.fill (0.0);
    count.fill (0);
    energyTotal = 0.0;
    blocks = 0;
}

void LevelAnalyzer::RangeHistogram::add (double meanSquare) noexcept
{
    const float loudness = meanSquareToLufs (meanSquare);

    if (loudness <= histogramMinLufs)   // absolute gate: -70 LUFS
        return;

    const int bin = std::clamp ((int) ((loudness - histogramMinLufs) / histogramStepLu), 0, histogramBins - 1);
    energy[(size_t) bin] += meanSquare;
    ++count[(size_t) bin];
    energyTotal += meanSquare;
    ++blocks;
}

float LevelAnalyzer::RangeHistogram::range() const noexcept
{
    if (blocks == 0)
        return 0.0f;

    // EBU Tech 3342: relative gate 20 LU below the (power) mean of the absolute-gated
    // short-term values, then LRA = 95th percentile - 10th percentile of what is left.
    const float relativeGate = meanSquareToLufs (energyTotal / (double) blocks) - 20.0f;
    const int firstBin = std::clamp ((int) std::ceil ((relativeGate - histogramMinLufs) / histogramStepLu - 0.5f),
                                     0, histogramBins);

    std::uint64_t n = 0;

    for (int b = firstBin; b < histogramBins; ++b)
        n += count[(size_t) b];

    if (n < 2)
        return 0.0f;

    const auto lowIndex  = (std::uint64_t) std::llround ((double) (n - 1) * 0.10);
    const auto highIndex = (std::uint64_t) std::llround ((double) (n - 1) * 0.95);
    float low = 0.0f, high = 0.0f;
    bool lowFound = false;
    std::uint64_t seen = 0;

    for (int b = firstBin; b < histogramBins; ++b)
    {
        seen += count[(size_t) b];
        const float centre = histogramMinLufs + ((float) b + 0.5f) * histogramStepLu;

        if (! lowFound && seen > lowIndex)
        {
            low = centre;
            lowFound = true;
        }

        if (seen > highIndex)
        {
            high = centre;
            break;
        }
    }

    return std::max (0.0f, high - low);
}
}
