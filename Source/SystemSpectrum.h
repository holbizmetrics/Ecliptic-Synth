#pragma once

// A moon system as a sound: each moon's orbital frequency becomes one sine partial.
// No JUCE dependency, unit-tested on its own.
//
// Pitch modes, as for the two-voice pair:
//   RawRatio       one shared octave shift for all partials, so the measured frequency
//                  ratios between the moons survive exactly. The slowest moon lands in
//                  the browsing window.
//   ResonanceLock  like RawRatio, but moons in a known resonance chain are snapped to
//                  the chain's ideal ratios (e.g. Pluto's 1:3:4:5:6 periods).
//   Playable       RawRatio, then each partial quantized to the nearest semitone.
// Partial loudness: Equal (a design choice that lets every ratio be heard) or BySize
// (amplitude proportional to the moon's radius, a design mapping on measured radii).

#include "PitchMath.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ecliptic::spectrum
{
    constexpr int kMaxPartials = 8;

    enum class Weights { Equal = 0, BySize = 1 };

    struct Moon
    {
        double periodS { 0.0 };
        double radiusKm { 0.0 };
        int chainMultiple { 0 };   // period multiple in a resonance chain, 0 if none
        int sourceIndex { -1 };    // caller's index, carried through sorting
    };

    struct Input
    {
        std::array<Moon, kMaxPartials> moons {};
        int count { 0 };
        pitch::PitchMode mode { pitch::PitchMode::RawRatio };
        Weights weights { Weights::Equal };
        double transposeSemitones { 0.0 };
        double a4Hz { pitch::kDefaultA4Hz };
        double windowLowHz { pitch::kDefaultWindowLowHz };
        double maxHz { 20000.0 };  // partials above this (or Nyquist) are dropped
    };

    struct Partial
    {
        double hz { 0.0 };
        double amp { 0.0 };        // normalised: the amplitudes of the kept partials sum to 1
        double shiftedHz { 0.0 };  // 2^n / period, before lock, quantize or transpose
        int sourceIndex { -1 };
        bool locked { false };
    };

    struct Output
    {
        std::array<Partial, kMaxPartials> partials {};
        int count { 0 };           // kept partials, slowest moon first
        int dropped { 0 };         // partials above maxHz
        int octaves { 0 };         // the shared shift n
        bool anyLocked { false };
    };

    inline Output compute (Input in) noexcept
    {
        Output out;
        const auto n = std::clamp (in.count, 0, kMaxPartials);
        if (n == 0)
            return out;

        // Slowest moon (longest period, lowest frequency) first.
        std::sort (in.moons.begin(), in.moons.begin() + n,
                   [] (const Moon& a, const Moon& b) { return a.periodS > b.periodS; });

        const auto f0 = pitch::frequencyFromPeriod (in.moons[0].periodS);
        out.octaves = pitch::autoOctaveShift (f0, in.windowLowHz);

        // Resonance lock applies if the slowest moon and at least one other are in a chain.
        const auto baseMultiple = in.moons[0].chainMultiple;
        const auto transpose = std::exp2 (in.transposeSemitones / 12.0);
        double maxRadius = 0.0;
        for (int i = 0; i < n; ++i)
            maxRadius = std::max (maxRadius, in.moons[static_cast<size_t> (i)].radiusKm);

        std::array<Partial, kMaxPartials> all {};
        for (int i = 0; i < n; ++i)
        {
            const auto& m = in.moons[static_cast<size_t> (i)];
            auto& p = all[static_cast<size_t> (i)];
            p.sourceIndex = m.sourceIndex;
            p.shiftedHz = pitch::shiftOctaves (pitch::frequencyFromPeriod (m.periodS), out.octaves);
            p.hz = p.shiftedHz;

            if (in.mode == pitch::PitchMode::ResonanceLock && baseMultiple > 0 && m.chainMultiple > 0)
            {
                // Periods are proportional to the multiples, so frequencies to their inverses.
                p.hz = all[0].shiftedHz * static_cast<double> (baseMultiple) / static_cast<double> (m.chainMultiple);
                p.locked = i > 0;
                out.anyLocked = out.anyLocked || p.locked;
            }
            else if (in.mode == pitch::PitchMode::Playable)
            {
                p.hz = pitch::quantizeChromatic (p.hz, in.a4Hz);
            }

            p.hz *= transpose;
            p.amp = (in.weights == Weights::BySize && maxRadius > 0.0) ? m.radiusKm / maxRadius : 1.0;
        }

        // Keep the partials below maxHz, then normalise their amplitudes to sum to 1.
        double sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto& p = all[static_cast<size_t> (i)];
            if (p.hz > 0.0 && p.hz <= in.maxHz)
            {
                out.partials[static_cast<size_t> (out.count++)] = p;
                sum += p.amp;
            }
            else
            {
                ++out.dropped;
            }
        }

        for (int i = 0; i < out.count; ++i)
            out.partials[static_cast<size_t> (i)].amp = sum > 0.0 ? out.partials[static_cast<size_t> (i)].amp / sum : 0.0;

        return out;
    }
} // namespace ecliptic::spectrum
