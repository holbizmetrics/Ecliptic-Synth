#include "SystemSpectrum.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace ecliptic;
using namespace ecliptic::spectrum;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    constexpr double day = 86400.0;

    // Pluto's moons, JPL periods and radii, chain multiples from Showalter & Hamilton (2015).
    Input pluto (pitch::PitchMode mode, Weights w = Weights::Equal)
    {
        Input in;
        in.moons = { Moon { 6.387222 * day, 606.0, 1, 0 }, Moon { 20.16 * day, 5.2, 3, 1 }, Moon { 24.85 * day, 18.0, 4, 2 },
                     Moon { 32.17 * day, 6.0, 5, 3 },      Moon { 38.20 * day, 18.5, 6, 4 } };
        in.count = 5;
        in.mode = mode;
        in.weights = w;
        return in;
    }

    double cents (double a, double b) { return 1200.0 * std::log2 (b / a); }
}

TEST_CASE ("Raw ratio keeps the measured ratios with one shared shift, slowest moon first", "[spectrum]")
{
    const auto out = compute (pluto (pitch::PitchMode::RawRatio));
    REQUIRE (out.count == 5);
    REQUIRE (out.partials[0].sourceIndex == 4);                       // Hydra, the slowest, is the base
    REQUIRE (out.partials[0].hz >= pitch::kDefaultWindowLowHz);
    REQUIRE (out.partials[0].hz < 2.0 * pitch::kDefaultWindowLowHz);

    // Charon's partial sits at Hydra's period / Charon's period above Hydra.
    REQUIRE_THAT (out.partials[4].hz / out.partials[0].hz, WithinRel (38.20 / 6.387222, 1e-12));
    // The measured "octave" partial (Styx) is closer to a major seventh: about 1106 cents.
    REQUIRE_THAT (cents (out.partials[0].hz, out.partials[3].hz), WithinAbs (1106.0, 2.0));
    REQUIRE_FALSE (out.anyLocked);
}

TEST_CASE ("Resonance lock gives Pluto's ideal undertone chord", "[spectrum]")
{
    const auto out = compute (pluto (pitch::PitchMode::ResonanceLock));
    REQUIRE (out.anyLocked);
    const auto base = out.partials[0].hz;                              // Hydra, multiple 6
    REQUIRE_THAT (out.partials[1].hz / base, WithinRel (6.0 / 5.0, 1e-12));   // Kerberos: minor third
    REQUIRE_THAT (out.partials[2].hz / base, WithinRel (6.0 / 4.0, 1e-12));   // Nix: fifth
    REQUIRE_THAT (out.partials[3].hz / base, WithinRel (6.0 / 3.0, 1e-12));   // Styx: octave
    REQUIRE_THAT (out.partials[4].hz / base, WithinRel (6.0 / 1.0, 1e-12));   // Charon: octave + fifth above that
}

TEST_CASE ("Playable quantizes each partial; transpose moves them all", "[spectrum]")
{
    auto in = pluto (pitch::PitchMode::Playable);
    const auto a = compute (in);
    for (int i = 0; i < a.count; ++i)
    {
        const auto semis = 12.0 * std::log2 (a.partials[static_cast<size_t> (i)].hz / 440.0);
        REQUIRE_THAT (semis, WithinAbs (std::round (semis), 1e-9));
    }

    in.transposeSemitones = 12.0;
    const auto b = compute (in);
    for (int i = 0; i < a.count; ++i)
        REQUIRE_THAT (b.partials[static_cast<size_t> (i)].hz, WithinRel (2.0 * a.partials[static_cast<size_t> (i)].hz, 1e-12));
}

TEST_CASE ("Amplitudes sum to 1; by size follows the radii", "[spectrum]")
{
    const auto eq = compute (pluto (pitch::PitchMode::RawRatio, Weights::Equal));
    double sum = 0.0;
    for (int i = 0; i < eq.count; ++i) sum += eq.partials[static_cast<size_t> (i)].amp;
    REQUIRE_THAT (sum, WithinAbs (1.0, 1e-12));
    REQUIRE_THAT (eq.partials[0].amp, WithinAbs (0.2, 1e-12));

    const auto bs = compute (pluto (pitch::PitchMode::RawRatio, Weights::BySize));
    // Charon (606 km) against Hydra (18.5 km).
    REQUIRE_THAT (bs.partials[4].amp / bs.partials[0].amp, WithinRel (606.0 / 18.5, 1e-12));
}

TEST_CASE ("Partials above the limit are dropped and the rest renormalised", "[spectrum]")
{
    Input in;   // Neptune-like spread: Nereid 360 d, Triton 5.88 d, Proteus 1.12 d
    in.moons = { Moon { 1.1229 * day, 208.0, 0, 0 }, Moon { 5.8792 * day, 1352.6, 0, 1 }, Moon { 360.133039 * day, 170.0, 0, 2 } };
    in.count = 3;
    const auto out = compute (in);
    REQUIRE (out.dropped == 1);                     // Proteus lands above 20 kHz
    REQUIRE (out.count == 2);
    REQUIRE_THAT (out.partials[0].amp + out.partials[1].amp, WithinAbs (1.0, 1e-12));
}

TEST_CASE ("Empty and single-moon systems are safe", "[spectrum]")
{
    Input none;
    REQUIRE (compute (none).count == 0);

    Input one;
    one.moons[0] = Moon { 27.322 * day, 1737.4, 0, 0 };
    one.count = 1;
    const auto out = compute (one);
    REQUIRE (out.count == 1);
    REQUIRE_THAT (out.partials[0].amp, WithinAbs (1.0, 1e-12));
}
