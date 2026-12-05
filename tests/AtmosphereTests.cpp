#include "Atmosphere.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <complex>

using namespace ecliptic::atmosphere;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
    // Same rough values as data/bodies.json.
    Air earth() { return { 101300.0, 288.0, 0.02897, 1.40, 3.4e-5, 343.0 }; }
    Air mars()  { return { 600.0, 210.0, 0.04334, 1.29, 1.9e-5, 240.0 }; }
    Air pluto() { return { 1.0, 40.0, 0.0280, 1.40, 5.2e-6, 0.0 }; }

    double magnitudeAt (const std::vector<float>& taps, double hz, double sampleRate)
    {
        std::complex<double> sum {};
        for (size_t n = 0; n < taps.size(); ++n)
            sum += static_cast<double> (taps[n]) * std::polar (1.0, -2.0 * kPi * hz * static_cast<double> (n) / sampleRate);
        return std::abs (sum);
    }
}

TEST_CASE ("Ideal-gas density and speed of sound", "[atmosphere]")
{
    REQUIRE_THAT (density (earth()), WithinRel (1.226, 0.01));
    REQUIRE_THAT (computedSpeedOfSound (earth()), WithinRel (340.2, 0.01));
    REQUIRE_THAT (speedOfSound (pluto()), WithinRel (128.9, 0.01));   // computed: no measured value
    REQUIRE_THAT (speedOfSound (mars()), WithinAbs (240.0, 1e-12));   // measured value wins
}

TEST_CASE ("Classical absorption: thin cold air cuts far lower than dense air", "[atmosphere]")
{
    const auto fEarth = halfPowerHz (gaussianK (earth(), 10.0));
    const auto fMars  = halfPowerHz (gaussianK (mars(), 10.0));
    const auto fPluto = halfPowerHz (gaussianK (pluto(), 10.0));

    REQUIRE (fEarth > 20000.0);                       // no audible classical loss at 10 m
    REQUIRE_THAT (fMars, WithinRel (4355.0, 0.02));   // a few kHz
    REQUIRE_THAT (fPluto, WithinRel (246.5, 0.02));   // right around the tones Ecliptic plays
}

TEST_CASE ("Loss grows with distance and with frequency squared", "[atmosphere]")
{
    const auto k10 = gaussianK (pluto(), 10.0);
    REQUIRE_THAT (gaussianK (pluto(), 40.0), WithinRel (4.0 * k10, 1e-12));
    REQUIRE_THAT (attenuationDb (k10, 2.0 * 300.0), WithinRel (4.0 * attenuationDb (k10, 300.0), 1e-12));
    REQUIRE_THAT (attenuationDb (k10, halfPowerHz (k10)), WithinAbs (3.0, 1e-9));
}

TEST_CASE ("Impedance level relative to Earth", "[atmosphere]")
{
    REQUIRE_THAT (impedanceLevelDb (earth(), earth()), WithinAbs (0.0, 1e-12));
    REQUIRE (impedanceLevelDb (mars(), earth()) < -35.0);
    REQUIRE (impedanceLevelDb (pluto(), earth()) < -85.0);
}

TEST_CASE ("Gaussian FIR has unit DC gain and -3 dB at the half-power frequency", "[atmosphere]")
{
    constexpr double fs = 48000.0;
    const auto k = gaussianK (pluto(), 10.0);
    const auto taps = gaussianImpulse (k, fs);

    REQUIRE (taps.size() % 2 == 1);
    REQUIRE_THAT (magnitudeAt (taps, 0.0, fs), WithinAbs (1.0, 1e-6));
    REQUIRE_THAT (20.0 * std::log10 (magnitudeAt (taps, halfPowerHz (k), fs)), WithinAbs (-3.0, 0.1));
    REQUIRE_THAT (20.0 * std::log10 (magnitudeAt (taps, 600.0, fs)), WithinAbs (-attenuationDb (k, 600.0), 0.3));
}

TEST_CASE ("Negligible loss gives the identity filter; missing air data is safe", "[atmosphere]")
{
    REQUIRE (gaussianImpulse (gaussianK (earth(), 10.0), 48000.0).size() == 1);
    REQUIRE (gaussianImpulse (0.0, 48000.0).size() == 1);

    Air none {};
    REQUIRE_FALSE (isValid (none));
    REQUIRE (gaussianK (none, 10.0) == 0.0);
    REQUIRE (impedanceLevelDb (none, earth()) == 0.0);
}

TEST_CASE ("Sigma cap bounds the filter length", "[atmosphere]")
{
    const auto taps = gaussianImpulse (gaussianK (pluto(), 10000.0), 48000.0, 128.0);
    REQUIRE (taps.size() == 2 * 448 + 1);
}

TEST_CASE ("Matched makeup: exact for a sine, monotonic in pitch, capped", "[atmosphere]")
{
    const auto k = gaussianK (pluto(), 10.0);
    REQUIRE_THAT (matchedMakeup (k, 300.0, false, 48000.0), WithinRel (std::exp (k * 300.0 * 300.0), 1e-12));

    double previous = 1.0;
    for (double f = 50.0; f < 2000.0; f *= 1.1)
    {
        const auto g = matchedMakeup (k, f, true, 48000.0);
        REQUIRE (g >= previous - 1e-12);
        previous = g;
    }

    REQUIRE_THAT (matchedMakeup (k, 5000.0, false, 48000.0), WithinAbs (15.85, 1e-12));
    REQUIRE (matchedMakeup (0.0, 300.0, true, 48000.0) == 1.0);
}

TEST_CASE ("Effective k matches the realised filter, including the length cap", "[atmosphere]")
{
    constexpr double fs = 96000.0;
    REQUIRE (effectiveGaussianK (gaussianK (earth(), 10.0), 48000.0) == 0.0);     // identity filter

    const auto kSmall = gaussianK (pluto(), 10.0);
    REQUIRE_THAT (effectiveGaussianK (kSmall, fs), WithinRel (kSmall, 1e-12));   // no cap

    const auto kBig = gaussianK (pluto(), 200.0);                                 // sigma > 128 samples at 96 kHz
    const auto kEff = effectiveGaussianK (kBig, fs);
    REQUIRE (kEff < kBig);
    const auto taps = gaussianImpulse (kBig, fs);
    REQUIRE_THAT (20.0 * std::log10 (magnitudeAt (taps, halfPowerHz (kEff), fs)), WithinAbs (-3.0, 0.1));
}

TEST_CASE ("A filter's realised k follows the running sample rate", "[atmosphere]")
{
    const auto k = gaussianK (pluto(), 10.0);
    const auto sigma = gaussianSigmaSamples (k, 48000.0);
    REQUIRE_THAT (kForSigmaSamples (sigma, 48000.0), WithinRel (k, 1e-12));
    REQUIRE_THAT (kForSigmaSamples (sigma, 96000.0), WithinRel (k / 4.0, 1e-12));   // same taps, double rate: a quarter of k
    REQUIRE (kForSigmaSamples (0.0, 48000.0) == 0.0);
}
