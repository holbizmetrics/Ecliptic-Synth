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

    inline double centsBetween (double hzLow, double hzHigh) noexcept
    {
        return (hzLow > 0.0 && hzHigh > 0.0) ? 1200.0 * std::log2 (hzHigh / hzLow) : 0.0;
    }

    // ---------------------------------------------------------------------
    // Two-voice pitch modes
    // ---------------------------------------------------------------------
    //
    // Playable       Each voice is shifted into the window on its own, then
    //                quantized. Keeps pitch classes (intervals modulo octaves),
    //                NOT the measured frequency ratio. Good for browsing worlds.
    // RawRatio       ONE shared octave shift for both voices, chosen so the
    //                lower voice lands in the window. The measured ratio
    //                survives exactly. No quantizing.
    // ResonanceLock  Like RawRatio, but voice B is snapped to the idealized
    //                resonance ratio (e.g. 3:2). Voice A stays on its measured
    //                tone. Falls back to RawRatio when no lock ratio is given.
    enum class PitchMode { Playable = 0, RawRatio = 1, ResonanceLock = 2 };

    struct PairInput
    {
        double periodA { 0.0 };            // seconds
        double periodB { 0.0 };            // seconds
        PitchMode mode { PitchMode::RawRatio };
        double lockRatioBOverA { 0.0 };    // f_B / f_A for ResonanceLock; <= 0 means none
        double transposeSemitones { 0.0 }; // keyboard transpose, applied to both voices
        double a4Hz { kDefaultA4Hz };
        double windowLowHz { kDefaultWindowLowHz };
    };

    struct PairTones
    {
        double hzA { 0.0 };                // final pitch: after quantize, lock and transpose
        double hzB { 0.0 };
        double shiftedA { 0.0 };           // 2^n / period: the octave-shifted data frequency,
        double shiftedB { 0.0 };           // before quantize, lock or transpose
        int octavesA { 0 };
        int octavesB { 0 };
        bool locked { false };             // true when the resonance lock was applied
        bool inAudibleRange { true };      // both voices within 20 Hz to 20 kHz
    };

    inline PairTones computePair (const PairInput& in) noexcept
    {
        PairTones out;
        const auto fA = frequencyFromPeriod (in.periodA);
        const auto fB = frequencyFromPeriod (in.periodB);

        if (in.mode == PitchMode::Playable)
        {
            out.octavesA = autoOctaveShift (fA, in.windowLowHz);
            out.octavesB = autoOctaveShift (fB, in.windowLowHz);
            out.shiftedA = shiftOctaves (fA, out.octavesA);
            out.shiftedB = shiftOctaves (fB, out.octavesB);
            out.hzA = quantizeChromatic (out.shiftedA, in.a4Hz);
            out.hzB = quantizeChromatic (out.shiftedB, in.a4Hz);
        }
        else
        {
            const auto lower = (fA > 0.0 && fB > 0.0) ? (fA < fB ? fA : fB) : (fA > 0.0 ? fA : fB);
            const auto shared = autoOctaveShift (lower, in.windowLowHz);
            out.octavesA = out.octavesB = shared;
            out.shiftedA = out.hzA = shiftOctaves (fA, shared);
            out.shiftedB = out.hzB = shiftOctaves (fB, shared);

            if (in.mode == PitchMode::ResonanceLock && in.lockRatioBOverA > 0.0)
            {
                out.hzB = out.hzA * in.lockRatioBOverA;
                out.locked = true;
            }
        }

        const auto t = std::exp2 (in.transposeSemitones / 12.0);
        out.hzA *= t;
        out.hzB *= t;

        out.inAudibleRange = out.hzA >= 20.0 && out.hzA <= 20000.0 && out.hzB >= 20.0 && out.hzB <= 20000.0;
        return out;
    }
} // namespace ecliptic::pitch
