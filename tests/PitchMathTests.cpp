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

// ---------------------------------------------------------------------------
// Two-voice modes, pinned on the Pluto : Neptune demo (2:3 orbital resonance)
// ---------------------------------------------------------------------------
namespace
{
    constexpr double year           = 365.25 * day;
    constexpr double plutoOrbitS    = 247.94 * year;
    constexpr double neptuneOrbitS  = 164.8 * year;
    constexpr double measuredRatio  = 247.94 / 164.8;   // f_Neptune / f_Pluto ~= 1.5045

    PairInput plutoNeptune (PitchMode mode)
    {
        PairInput in;
        in.periodA = plutoOrbitS;
        in.periodB = neptuneOrbitS;
        in.mode = mode;
        in.lockRatioBOverA = 3.0 / 2.0;  // Pluto orbits 2 times per 3 Neptune orbits
        return in;
    }
}

TEST_CASE ("Playable mode keeps pitch classes but inverts Pluto:Neptune into a fourth", "[pitch][modes]")
{
    const auto p = computePair (plutoNeptune (PitchMode::Playable));

    // Different per-voice shifts: Pluto 41 octaves, Neptune 40.
    REQUIRE (p.octavesA == 41);
    REQUIRE (p.octavesB == 40);
    REQUIRE (p.hzA > p.hzB);                                           // Pluto now sits ABOVE Neptune
    REQUIRE_THAT (p.hzA / p.hzB, WithinRel (std::exp2 (5.0 / 12.0), 1e-9)); // quantized perfect fourth
    REQUIRE_FALSE (p.locked);
}

TEST_CASE ("Raw ratio mode preserves the measured ratio with one shared shift", "[pitch][modes]")
{
    const auto p = computePair (plutoNeptune (PitchMode::RawRatio));

    REQUIRE (p.octavesA == p.octavesB);
    REQUIRE (p.hzA >= kDefaultWindowLowHz);                            // lower voice lands in the window
    REQUIRE (p.hzA < 2.0 * kDefaultWindowLowHz);
    REQUIRE_THAT (p.hzB / p.hzA, WithinRel (measuredRatio, 1e-12));
    REQUIRE_THAT (centsBetween (p.hzA * 1.5, p.hzB), WithinAbs (5.2, 0.1)); // ~5 cents wide of a pure fifth
    REQUIRE_FALSE (p.locked);
}

TEST_CASE ("Resonance lock snaps B to an exact 3:2 and leaves A measured", "[pitch][modes]")
{
    const auto raw    = computePair (plutoNeptune (PitchMode::RawRatio));
    const auto locked = computePair (plutoNeptune (PitchMode::ResonanceLock));

    REQUIRE (locked.locked);
    REQUIRE_THAT (locked.hzA, WithinRel (raw.hzA, 1e-12));
    REQUIRE_THAT (locked.hzB / locked.hzA, WithinRel (1.5, 1e-12));
}

TEST_CASE ("Resonance lock without a ratio falls back to raw ratio", "[pitch][modes]")
{
    auto in = plutoNeptune (PitchMode::ResonanceLock);
    in.lockRatioBOverA = 0.0;
    const auto p = computePair (in);

    REQUIRE_FALSE (p.locked);
    REQUIRE_THAT (p.hzB / p.hzA, WithinRel (measuredRatio, 1e-12));
}

TEST_CASE ("Keyboard transpose moves both voices and keeps their ratio", "[pitch][modes]")
{
    for (auto mode : { PitchMode::Playable, PitchMode::RawRatio, PitchMode::ResonanceLock })
    {
        auto in = plutoNeptune (mode);
        const auto base = computePair (in);
        in.transposeSemitones = 12.0;
        const auto up = computePair (in);

        REQUIRE_THAT (up.hzA, WithinRel (2.0 * base.hzA, 1e-12));
        REQUIRE_THAT (up.hzB / up.hzA, WithinRel (base.hzB / base.hzA, 1e-12));
    }
}

TEST_CASE ("Raw ratio flags pairs too far apart to hear", "[pitch][modes]")
{
    PairInput in;
    in.periodA = 557.0 * year;   // Eris orbit
    in.periodB = 3.915 * hour;   // Haumea spin: ~2^20 faster
    in.mode = PitchMode::RawRatio;

    REQUIRE_FALSE (computePair (in).inAudibleRange);

    in.mode = PitchMode::Playable;
    REQUIRE (computePair (in).inAudibleRange);
}

TEST_CASE ("Shifted frequency is 2^n / period and stays separate from the final pitch", "[pitch][modes]")
{
    auto in = plutoNeptune (PitchMode::Playable);
    in.transposeSemitones = 3.0;
    const auto p = computePair (in);

    REQUIRE_THAT (p.shiftedA, WithinRel (std::ldexp (1.0, p.octavesA) / plutoOrbitS, 1e-12));
    REQUIRE_THAT (p.shiftedB, WithinRel (std::ldexp (1.0, p.octavesB) / neptuneOrbitS, 1e-12));
    REQUIRE (std::abs (p.hzA - p.shiftedA) > 1.0);   // quantize + transpose moved the final pitch

    const auto locked = computePair (plutoNeptune (PitchMode::ResonanceLock));
    REQUIRE_THAT (locked.shiftedB / locked.shiftedA, WithinRel (measuredRatio, 1e-12)); // shifted keeps data
    REQUIRE_THAT (locked.hzB / locked.hzA, WithinRel (1.5, 1e-12));                     // final is locked
}

TEST_CASE ("Invalid input is safe", "[pitch]")
{
    REQUIRE (frequencyFromPeriod (0.0) == 0.0);
    REQUIRE (autoOctaveShift (0.0) == 0);
    REQUIRE (quantizeChromatic (-1.0) == 0.0);
}
