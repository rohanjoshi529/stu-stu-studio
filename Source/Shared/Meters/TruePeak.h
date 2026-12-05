#pragma once

#include <array>
#include <cmath>
#include <algorithm>

namespace stu
{
    /** True-peak detector per ITU-R BS.1770-4 Annex 2: the signal is oversampled
        (4x at 44.1/48 kHz, 2x at 88.2/96 kHz, 1x at 176.4 kHz and above) with a
        windowed-sinc interpolation filter, and the highest absolute value of the
        oversampled signal is the true peak.

        Fixed-size memory, no allocation: safe for the audio thread. The filter is
        designed in prepare() (not on the audio thread). */
    class TruePeakDetector
    {
    public:
        static constexpr int maxFactor = 4;
        static constexpr int tapsPerPhase = 24;

        void prepare (double sampleRate) noexcept
        {
            factor = sampleRate <= 50000.0 ? 4 : (sampleRate <= 100000.0 ? 2 : 1);
            design();
            reset();
        }

        void reset() noexcept
        {
            history.fill (0.0f);
            writePos = 0;
        }

        int getOversamplingFactor() const noexcept   { return factor; }

        /** Feeds one sample; returns the largest absolute value among the original
            sample and the interpolated points just before it. */
        float processSample (float x) noexcept
        {
            float peak = std::abs (x);

            if (factor == 1)
                return peak;

            // Write twice so the last tapsPerPhase samples are always contiguous.
            writePos = (writePos + 1) % tapsPerPhase;
            history[(size_t) writePos] = x;
            history[(size_t) (writePos + tapsPerPhase)] = x;
            const float* recent = history.data() + writePos + 1;   // oldest .. newest

            for (int p = 0; p < factor; ++p)
            {
                const float* h = coefficients[(size_t) p].data();
                float y = 0.0f;

                for (int k = 0; k < tapsPerPhase; ++k)
                    y += h[k] * recent[k];

                peak = std::max (peak, std::abs (y));
            }

            return peak;
        }

    private:
        void design() noexcept
        {
            // Kaiser-windowed sinc, cutoff at the original Nyquist frequency.
            const int length = factor * tapsPerPhase;
            const double centre = (length - 1) * 0.5;
            const double beta = 8.0;
            const double pi = 3.14159265358979323846;

            const auto besselI0 = [] (double v)
            {
                double sum = 1.0, term = 1.0;

                for (int k = 1; k < 30; ++k)
                {
                    term *= (v / (2.0 * k)) * (v / (2.0 * k));
                    sum += term;
                }

                return sum;
            };

            const double norm = besselI0 (beta);

            for (int p = 0; p < maxFactor; ++p)
                coefficients[(size_t) p].fill (0.0f);

            for (int p = 0; p < factor; ++p)
            {
                double sum = 0.0;
                std::array<double, tapsPerPhase> phase {};

                for (int k = 0; k < tapsPerPhase; ++k)
                {
                    // Tap index in the full filter; k = 0 is applied to the oldest sample.
                    const int n = p + factor * (tapsPerPhase - 1 - k);
                    const double x = (n - centre) / factor;
                    const double sinc = std::abs (x) < 1.0e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
                    const double r = (n - centre) / centre;
                    const double window = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / norm;
                    phase[(size_t) k] = sinc * window;
                    sum += phase[(size_t) k];
                }

                for (int k = 0; k < tapsPerPhase; ++k)
                    coefficients[(size_t) p][(size_t) k] = (float) (phase[(size_t) k] / sum);   // unity gain at DC
            }
        }

        int factor = 4;
        std::array<std::array<float, tapsPerPhase>, maxFactor> coefficients {};
        std::array<float, 2 * tapsPerPhase> history {};
        int writePos = 0;
    };
}
