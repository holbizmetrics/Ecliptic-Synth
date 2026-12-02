#pragma once

// Pure pitch math for Ecliptic. No JUCE dependency, so it can be unit-tested on its own.
//
// Core rule: a physical frequency f = 1 / period is shifted up by whole octaves
// until it lands in an audible window: f_audio = f * 2^n. Octave shifting keeps
// the ratios between bodies intact.

#include <cmath>

namespace ecliptic::pitch
{
    constexpr double kDefaultWindowLowHz = 200.0;   // auto octave shift lands in [low, 2 * low)
    constexpr double kDefaultA4Hz        = 440.0;

    // Physical frequency in Hz for a period in seconds. Returns 0 for invalid periods.
    inline double frequencyFromPeriod (double periodSeconds) noexcept
    {
        return periodSeconds > 0.0 ? 1.0 / periodSeconds : 0.0;
    }

    // Smallest n >= 0 such that hz * 2^n >= windowLowHz. Returns 0 for hz <= 0.
    inline int autoOctaveShift (double hz, double windowLowHz = kDefaultWindowLowHz) noexcept
    {
        if (hz <= 0.0 || windowLowHz <= 0.0)
            return 0;

        const auto n = static_cast<int> (std::ceil (std::log2 (windowLowHz / hz)));
        return n > 0 ? n : 0;
    }

    inline double shiftOctaves (double hz, int octaves) noexcept
    {
        return std::ldexp (hz, octaves);
    }

    // Period -> audible tone using the automatic octave shift.
    inline double audibleTone (double periodSeconds, double windowLowHz = kDefaultWindowLowHz) noexcept
    {
        const auto f = frequencyFromPeriod (periodSeconds);
        return shiftOctaves (f, autoOctaveShift (f, windowLowHz));
    }

    // Snap to the nearest equal-tempered semitone relative to A4.
    inline double quantizeChromatic (double hz, double a4Hz = kDefaultA4Hz) noexcept
    {
        if (hz <= 0.0)
            return 0.0;

        const auto semis = std::round (12.0 * std::log2 (hz / a4Hz));
        return a4Hz * std::exp2 (semis / 12.0);
    }

    // Voice B locked to voice A by a real resonance ratio (numerator : denominator).
    inline double ratioLock (double baseHz, int numerator, int denominator) noexcept
    {
        return denominator != 0 ? baseHz * static_cast<double> (numerator) / static_cast<double> (denominator)
                                : baseHz;
    }

    // Inclination detune: 0 degrees = no detune, 90 degrees = maxCents.
    inline double inclinationDetuneCents (double inclinationDeg, double maxCents = 50.0) noexcept
    {
        const auto clamped = inclinationDeg < 0.0 ? 0.0 : (inclinationDeg > 90.0 ? 90.0 : inclinationDeg);
        return maxCents * clamped / 90.0;
    }

    inline double applyCents (double hz, double cents) noexcept
    {
        return hz * std::exp2 (cents / 1200.0);
    }
} // namespace ecliptic::pitch
