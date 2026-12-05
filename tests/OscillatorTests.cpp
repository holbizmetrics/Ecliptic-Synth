#include "Oscillator.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace ecliptic::osc;

namespace
{
    constexpr double fs = 48000.0;
    constexpr double f0 = 293.66;   // Haumea's quantized spin tone (D4)

    template <typename Fn>
    std::vector<double> render (Fn fn, int n)
    {
        std::vector<double> x (static_cast<size_t> (n));
        double phase = 0.0;
        const auto dt = f0 / fs;
        for (auto& s : x)
        {
            s = fn (phase, dt);
            phase += dt;
            phase -= std::floor (phase);
        }
        return x;
    }

    double energyAt (const std::vector<double>& x, double hz)
    {
        const auto c = 2.0 * std::cos (kTwoPi * hz / fs);
        double s1 = 0.0, s2 = 0.0;
        for (const auto v : x)
        {
            const auto s0 = v + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        const auto n = static_cast<double> (x.size());
        return (s1 * s1 + s2 * s2 - c * s1 * s2) / (n * n);
    }
}

TEST_CASE ("PolyBLEP saw keeps the harmonics and cuts the aliasing", "[oscillator]")
{
    const int n = static_cast<int> (fs);
    const auto naive = render ([] (double p, double) { return naiveSaw (p); }, n);
    const auto blep  = render ([] (double p, double dt) { return blepSaw (p, dt); }, n);

    // Harmonic 100 (29.4 kHz) folds back to 48000 - 29366 = 18634 Hz, between real harmonics.
    const auto alias = fs - 100.0 * f0;
    const auto aliasDrop = 10.0 * std::log10 (energyAt (naive, alias) / energyAt (blep, alias));
    REQUIRE (aliasDrop > 10.0);

    // The fundamental and low harmonics stay within 0.5 dB.
    for (int k : { 1, 2, 3, 5 })
    {
        const auto diff = 10.0 * std::log10 (energyAt (blep, k * f0) / energyAt (naive, k * f0));
        REQUIRE (std::abs (diff) < 0.5);
    }
}

TEST_CASE ("PolyBLEP correction is zero away from the wrap", "[oscillator]")
{
    REQUIRE (polyBlep (0.5, 0.01) == 0.0);
    REQUIRE (polyBlep (0.0, 0.01) == -1.0);
    REQUIRE (polyBlep (0.3, 0.0) == 0.0);
}
