#include "Kepler.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace ecliptic::kepler;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE ("Kepler's equation is solved", "[kepler]")
{
    for (double e : { 0.0, 0.017, 0.244, 0.438, 0.751, 0.95 })
        for (double M = 0.0; M < kTwoPi; M += 0.37)
        {
            const auto E = eccentricAnomaly (M, e);
            REQUIRE_THAT (E - e * std::sin (E), WithinAbs (M, 1e-10));
        }
}

TEST_CASE ("Speed extremes follow from the eccentricity", "[kepler]")
{
    const double e = 0.438;   // Eris (JPL SBDB)
    REQUIRE_THAT (speedRatio (0.0, e), WithinRel (perihelionSpeedRatio (e), 1e-10));   // perihelion
    REQUIRE_THAT (speedRatio (0.5, e), WithinRel (aphelionSpeedRatio (e), 1e-10));     // aphelion
    // Eris: about +8.1 semitones at perihelion, -8.1 at aphelion at full depth.
    REQUIRE_THAT (12.0 * std::log2 (perihelionSpeedRatio (e)), WithinAbs (8.13, 0.02));
}

TEST_CASE ("A circular orbit does not modulate", "[kepler]")
{
    for (double ph = 0.0; ph < 1.0; ph += 0.1)
        REQUIRE (pitchFactor (ph, 0.0, 1.0) == 1.0);
    REQUIRE (pitchFactor (0.3, 0.4, 0.0) == 1.0);
}

TEST_CASE ("An eccentric body spends most of its orbit slow and far out", "[kepler]")
{
    // Kepler's second law: the fraction of time with speed below the r = a speed exceeds one half.
    const double e = 0.438;
    int slow = 0;
    const int steps = 10000;
    for (int i = 0; i < steps; ++i)
        if (speedRatio ((i + 0.5) / steps, e) < 1.0)
            ++slow;
    REQUIRE (static_cast<double> (slow) / steps > 0.6);
}

TEST_CASE ("Depth scales the bend in log pitch", "[kepler]")
{
    const double e = 0.244;   // Pluto (NSSDCA)
    const auto full = std::log2 (pitchFactor (0.0, e, 1.0));
    REQUIRE_THAT (std::log2 (pitchFactor (0.0, e, 0.25)), WithinRel (0.25 * full, 1e-10));
}
