#pragma once

// Kepler motion as a modulation source. No JUCE dependency, unit-tested on its own.
//
// A body on an eccentric orbit moves fastest at perihelion and slowest at aphelion.
// Time advances the mean anomaly M uniformly; Kepler's equation E - e sin E = M gives
// the eccentric anomaly E, the distance r / a = 1 - e cos E, and the vis-viva equation
// the speed relative to the speed at r = a:
//
//     v / v_a = sqrt (2a / r - 1)
//
// The SHAPE of this curve (how long the body lingers far out, how briefly it swoops
// in) is real orbital mechanics for the given eccentricity. The TIME SCALE (one orbit
// in a few seconds) and the DEPTH (how strongly speed bends pitch) are design choices.

#include <cmath>

namespace ecliptic::kepler
{
    constexpr double kTwoPi = 6.28318530717958647692;

    // Eccentric anomaly for mean anomaly M (radians) and eccentricity 0 <= e < 1.
    inline double eccentricAnomaly (double meanAnomaly, double e) noexcept
    {
        auto M = std::fmod (meanAnomaly, kTwoPi);
        if (M < 0.0)
            M += kTwoPi;

        auto E = e < 0.8 ? M : 3.14159265358979323846;
        for (int i = 0; i < 30; ++i)
        {
            const auto f = E - e * std::sin (E) - M;
            const auto step = f / (1.0 - e * std::cos (E));
            E -= step;
            if (std::abs (step) < 1.0e-13)
                break;
        }
        return E;
    }

    // r / a at orbit phase (0..1 = one orbit, 0 = perihelion).
    inline double distanceRatio (double phase, double e) noexcept
    {
        return 1.0 - e * std::cos (eccentricAnomaly (kTwoPi * phase, e));
    }

    // Orbital speed relative to the speed at r = a, at orbit phase (0 = perihelion).
    inline double speedRatio (double phase, double e) noexcept
    {
        if (e <= 0.0)
            return 1.0;
        const auto r = distanceRatio (phase, e);
        return std::sqrt (2.0 / r - 1.0);
    }

    // Pitch factor: speed ratio raised to the depth (0 = no effect, 1 = full speed ratio).
    inline double pitchFactor (double phase, double e, double depth) noexcept
    {
        return depth <= 0.0 ? 1.0 : std::pow (speedRatio (phase, e), depth);
    }

    // Extremes of the speed ratio: at perihelion and aphelion.
    inline double perihelionSpeedRatio (double e) noexcept { return std::sqrt ((1.0 + e) / (1.0 - e)); }
    inline double aphelionSpeedRatio (double e) noexcept   { return std::sqrt ((1.0 - e) / (1.0 + e)); }
} // namespace ecliptic::kepler
