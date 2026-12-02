#include "PitchMath.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace ecliptic::pitch;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    constexpr double hour = 3600.0;
    constexpr double day  = 86400.0;
}

TEST_CASE ("Haumea's spin lands near 298 Hz after 22 octaves", "[pitch]")
{
    const auto f = frequencyFromPeriod (3.915 * hour);
    REQUIRE (autoOctaveShift (f) == 22);
    REQUIRE_THAT (audibleTone (3.915 * hour), WithinAbs (297.6, 0.1));
}

TEST_CASE ("Pluto's spin lands near 243 Hz after 27 octaves", "[pitch]")
{
    const auto f = frequencyFromPeriod (6.387 * day);
    REQUIRE (autoOctaveShift (f) == 27);
    REQUIRE_THAT (audibleTone (6.387 * day), WithinAbs (243.2, 0.1));
}

TEST_CASE ("Auto shift always lands inside [low, 2 * low)", "[pitch]")
{
    for (double period : { 1.0, 60.0, 3.915 * hour, 23.934 * hour, 6.387 * day, 557.0 * 365.25 * day })
    {
        const auto tone = audibleTone (period);
        REQUIRE (tone >= kDefaultWindowLowHz);
        REQUIRE (tone < 2.0 * kDefaultWindowLowHz);
    }
}

TEST_CASE ("Equal octave shifts preserve the ratio between bodies", "[pitch]")
{
    const auto a = frequencyFromPeriod (10.0 * hour);
    const auto b = frequencyFromPeriod (15.0 * hour);
    REQUIRE_THAT (shiftOctaves (a, 20) / shiftOctaves (b, 20), WithinRel (a / b, 1e-12));
}

TEST_CASE ("Chromatic quantize snaps to the nearest semitone", "[pitch]")
{
    REQUIRE_THAT (quantizeChromatic (440.0), WithinAbs (440.0, 1e-9));
    REQUIRE_THAT (quantizeChromatic (297.6), WithinAbs (293.665, 0.01)); // D4
    REQUIRE_THAT (quantizeChromatic (450.0), WithinAbs (440.0, 1e-9));
}

TEST_CASE ("Ratio lock applies real resonances", "[pitch]")
{
    REQUIRE_THAT (ratioLock (200.0, 3, 2), WithinAbs (300.0, 1e-9));
    REQUIRE_THAT (ratioLock (200.0, 1, 0), WithinAbs (200.0, 1e-9));
}

TEST_CASE ("Inclination detune scales linearly and clamps", "[pitch]")
{
    REQUIRE_THAT (inclinationDetuneCents (0.0), WithinAbs (0.0, 1e-12));
    REQUIRE_THAT (inclinationDetuneCents (45.0), WithinAbs (25.0, 1e-12));
    REQUIRE_THAT (inclinationDetuneCents (120.0), WithinAbs (50.0, 1e-12));
    REQUIRE_THAT (applyCents (440.0, 1200.0), WithinAbs (880.0, 1e-9));
}

TEST_CASE ("Invalid input is safe", "[pitch]")
{
    REQUIRE (frequencyFromPeriod (0.0) == 0.0);
    REQUIRE (autoOctaveShift (0.0) == 0);
    REQUIRE (quantizeChromatic (-1.0) == 0.0);
}
