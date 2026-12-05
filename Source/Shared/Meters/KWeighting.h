#pragma once

#include <cmath>

namespace stu
{
    /** One second-order filter section (transposed direct form II, double precision). */
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept   { z1 = z2 = 0.0; }

        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    /** The ITU-R BS.1770 "K-weighting" filter (a high-shelf "head" filter followed by
        a high-pass), designed for any sample rate. At 48 kHz this gives exactly the
        coefficients printed in BS.1770. */
    struct KWeightingFilter
    {
        Biquad shelf, highPass;

        void prepare (double sampleRate) noexcept
        {
            constexpr double pi = 3.14159265358979323846;

            {   // Stage 1: high shelf, about +4 dB above ~1.5 kHz
                const double f0 = 1681.974450955533;
                const double gainDb = 3.999843853973347;
                const double q = 0.7071752369554196;
                const double k = std::tan (pi * f0 / sampleRate);
                const double vh = std::pow (10.0, gainDb / 20.0);
                const double vb = std::pow (vh, 0.4996667741545416);
                const double a0 = 1.0 + k / q + k * k;

                shelf.b0 = (vh + vb * k / q + k * k) / a0;
                shelf.b1 = 2.0 * (k * k - vh) / a0;
                shelf.b2 = (vh - vb * k / q + k * k) / a0;
                shelf.a1 = 2.0 * (k * k - 1.0) / a0;
                shelf.a2 = (1.0 - k / q + k * k) / a0;
            }

            {   // Stage 2: "RLB" high-pass at ~38 Hz
                const double f0 = 38.13547087602444;
                const double q = 0.5003270373238773;
                const double k = std::tan (pi * f0 / sampleRate);
                const double a0 = 1.0 + k / q + k * k;

                highPass.b0 = 1.0;
                highPass.b1 = -2.0;
                highPass.b2 = 1.0;
                highPass.a1 = 2.0 * (k * k - 1.0) / a0;
                highPass.a2 = (1.0 - k / q + k * k) / a0;
            }

            reset();
        }

        void reset() noexcept   { shelf.reset(); highPass.reset(); }

        double process (double x) noexcept   { return highPass.process (shelf.process (x)); }
    };
}
