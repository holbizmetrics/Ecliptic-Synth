#include "FirFilter.h"
#include "Atmosphere.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <atomic>
#include <thread>
#include <vector>

using ecliptic::dsp::SwappableFir;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Starts as the identity filter", "[fir]")
{
    SwappableFir f;
    std::vector<float> a { 0.5f, -0.25f, 1.0f }, b = a;
    f.process (a.data(), b.data(), 3);
    REQUIRE (a == std::vector<float> { 0.5f, -0.25f, 1.0f });
    REQUIRE (b == a);
}

TEST_CASE ("After a published swap, the impulse response equals the taps on both channels", "[fir]")
{
    SwappableFir f;
    const std::vector<float> taps { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    REQUIRE (f.publish (taps));
    REQUIRE_FALSE (f.publish (taps));          // still pending: writer must wait

    std::vector<float> warm (8, 0.0f), warm2 = warm;
    f.process (warm.data(), warm2.data(), 8);   // takes the swap (crossfade over silence)
    REQUIRE_FALSE (f.hasPendingSwap());
    REQUIRE (f.length() == 5);

    std::vector<float> x (8, 0.0f);
    x[0] = 1.0f;
    auto y = x;
    f.process (x.data(), y.data(), 8);
    for (size_t i = 0; i < taps.size(); ++i)
    {
        REQUIRE_THAT (x[i], WithinAbs (taps[i], 1e-7));
        REQUIRE_THAT (y[i], WithinAbs (taps[i], 1e-7));
    }
    REQUIRE_THAT (x[5], WithinAbs (0.0, 1e-7));
}

TEST_CASE ("Swap crossfades without a jump on a steady signal", "[fir]")
{
    SwappableFir f;
    std::vector<float> dc (256, 1.0f), dc2 = dc;
    f.process (dc.data(), dc2.data(), 256);

    // Unit-DC-gain Gaussian: on DC the output must stay 1 through the swap.
    REQUIRE (f.publish (ecliptic::atmosphere::gaussianImpulse (5.7e-6, 48000.0)));
    std::vector<float> x (2048, 1.0f), y = x;
    f.process (x.data(), y.data(), 2048);
    for (size_t i = 1100; i < x.size(); ++i)     // after the longer filter has filled its history
        REQUIRE_THAT (x[i], WithinAbs (1.0, 1e-4));
}

TEST_CASE ("Concurrent publish and process stay finite", "[fir]")
{
    SwappableFir f;
    std::atomic<bool> stop { false };
    std::thread writer ([&]
    {
        double k = 1.0e-8;
        while (! stop)
        {
            f.publish (ecliptic::atmosphere::gaussianImpulse (k, 48000.0));
            k = k < 1.0e-4 ? k * 1.7 : 1.0e-8;
        }
    });

    std::vector<float> a (64), b (64);
    bool finite = true;
    for (int block = 0; block < 4000; ++block)
    {
        for (int i = 0; i < 64; ++i) { a[static_cast<size_t> (i)] = (i % 2) ? 0.5f : -0.5f; b[static_cast<size_t> (i)] = 0.25f; }
        f.process (a.data(), b.data(), 64);
        for (int i = 0; i < 64; ++i)
            finite = finite && std::isfinite (a[static_cast<size_t> (i)]) && std::abs (a[static_cast<size_t> (i)]) <= 1.0f;
    }
    stop = true;
    writer.join();
    REQUIRE (finite);
}

TEST_CASE ("Per-set gains follow their own coefficients through a swap", "[fir]")
{
    SwappableFir f;
    REQUIRE (f.publish ({ 1.0f }, 3.0));                 // identity filter tagged 3
    auto gain = [] (double tag, int channel) { return static_cast<float> (tag) + static_cast<float> (channel); };

    std::vector<float> a (4, 1.0f), b (4, 1.0f);
    f.process (a.data(), b.data(), 4, gain);             // swap block: old set (tag 0) -> new set (tag 3)
    REQUIRE_THAT (a[3], WithinAbs (3.0, 1e-6));          // end of the crossfade: fully the new set's gain
    REQUIRE_THAT (b[3], WithinAbs (4.0, 1e-6));          // channel 1 gets its own gain

    std::vector<float> c (4, 1.0f), d (4, 1.0f);
    f.process (c.data(), d.data(), 4, gain);
    REQUIRE_THAT (c[0], WithinAbs (3.0, 1e-6));
    REQUIRE_THAT (d[0], WithinAbs (4.0, 1e-6));
}
