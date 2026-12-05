#pragma once

// Oscillator waveforms for Ecliptic. No JUCE dependency, unit-tested on its own.
//
// The saw is band-limited with PolyBLEP: a small polynomial correction around
// each wrap of the phase removes most of the aliasing a naive saw folds back
// into the audible range. That aliasing is harsh, inharmonic "sharpness" that
// belongs to the oscillator, not to the planetary data.

#include <cmath>

namespace ecliptic::osc
{
    constexpr double kTwoPi = 6.28318530717958647692;

    // PolyBLEP residual for a phase in [0, 1) and phase increment dt (= f / fs).
    inline double polyBlep (double t, double dt) noexcept
    {
        if (dt <= 0.0)
            return 0.0;

        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0;
        }

        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }

        return 0.0;
    }

    inline double naiveSaw (double phase) noexcept         { return 2.0 * phase - 1.0; }
    inline double sine (double phase) noexcept             { return std::sin (kTwoPi * phase); }

    inline double blepSaw (double phase, double dt) noexcept
    {
        return naiveSaw (phase) - polyBlep (phase, dt);
    }
} // namespace ecliptic::osc
