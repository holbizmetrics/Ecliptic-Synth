#pragma once

// Atmosphere physics for Ecliptic, v0. No JUCE dependency, unit-tested on its own.
//
// What is modelled: CLASSICAL sound absorption (viscosity + heat conduction).
// The amplitude of a plane wave decays as exp(-alpha * d), with
//
//     alpha(f) = 2 pi^2 f^2 mu_eff / (rho c^3)          [Np/m]
//     mu_eff   = 4/3 viscosity + (gamma - 1) conductivity / c_p
//     rho      = p M / (R T)                             (ideal gas)
//
// So over a distance d the magnitude response is a Gaussian in frequency:
// |H(f)| = exp(-k f^2) with k = 2 pi^2 mu_eff d / (rho c^3). Thin, cold air
// (small rho, small c) absorbs far more than dense air.
//
// What is NOT modelled yet: molecular relaxation (O2/N2 on Earth, CO2 on Mars).
// It dominates absorption at audio frequencies on Earth and Mars, so v0
// UNDERESTIMATES their high-frequency loss. Pluto and Titan are dominated by
// the classical term at the frequencies that matter here.

#include <cmath>
#include <vector>

namespace ecliptic::atmosphere
{
    constexpr double kGasConstant = 8.314462618;   // J / (mol K)
    constexpr double kPi          = 3.14159265358979323846;
    constexpr double kNpToDb      = 8.685889638;   // 20 / ln(10)
    constexpr double kHalfPowerNp = 0.345387764;   // 3 dB in nepers: ln(10^(3/20))

    struct Air
    {
        double pressurePa { 0.0 };
        double temperatureK { 0.0 };
        double molarMassKgMol { 0.0 };
        double heatCapacityRatio { 1.4 };
        double muEffPaS { 0.0 };
        double measuredSpeedOfSound { 0.0 };   // m/s; 0 means compute from the ideal gas law
    };

    inline bool isValid (const Air& a) noexcept
    {
        return a.pressurePa > 0.0 && a.temperatureK > 0.0 && a.molarMassKgMol > 0.0
            && a.heatCapacityRatio > 1.0 && a.muEffPaS > 0.0;
    }

    inline double density (const Air& a) noexcept
    {
        return isValid (a) ? a.pressurePa * a.molarMassKgMol / (kGasConstant * a.temperatureK) : 0.0;
    }

    inline double computedSpeedOfSound (const Air& a) noexcept
    {
        return isValid (a) ? std::sqrt (a.heatCapacityRatio * kGasConstant * a.temperatureK / a.molarMassKgMol) : 0.0;
    }

    inline double speedOfSound (const Air& a) noexcept
    {
        return a.measuredSpeedOfSound > 0.0 ? a.measuredSpeedOfSound : computedSpeedOfSound (a);
    }

    // Characteristic acoustic impedance rho * c in Pa s / m (rayl).
    inline double impedance (const Air& a) noexcept
    {
        return density (a) * speedOfSound (a);
    }

    // alpha / f^2 in Np / (m Hz^2).
    inline double absorptionPerHz2 (const Air& a) noexcept
    {
        const auto rho = density (a);
        const auto c   = speedOfSound (a);
        return (rho > 0.0 && c > 0.0) ? 2.0 * kPi * kPi * a.muEffPaS / (rho * c * c * c) : 0.0;
    }

    // Gaussian coefficient k for distance d: |H(f)| = exp(-k f^2).
    inline double gaussianK (const Air& a, double distanceM) noexcept
    {
        return absorptionPerHz2 (a) * (distanceM > 0.0 ? distanceM : 0.0);
    }

    inline double attenuationDb (double k, double hz) noexcept
    {
        return kNpToDb * k * hz * hz;
    }

    // Frequency where the loss reaches 3 dB; returns 0 when there is no loss.
    inline double halfPowerHz (double k) noexcept
    {
        return k > 0.0 ? std::sqrt (kHalfPowerNp / k) : 0.0;
    }

    // Level of the same source in this air relative to reference air, from impedance only
    // (a source with fixed surface motion radiates pressure proportional to rho c).
    inline double impedanceLevelDb (const Air& a, const Air& reference) noexcept
    {
        const auto z = impedance (a), zr = impedance (reference);
        return (z > 0.0 && zr > 0.0) ? 20.0 * std::log10 (z / zr) : 0.0;
    }

    // Gain that restores a voice's power after the filter |H(f)| = exp(-k f^2), computed
    // from its fundamental and waveform: a sine has one partial, a saw has partials
    // h * f with amplitude 1 / h up to Nyquist. Capped at maxGain (default +24 dB).
    // Monotonic: never decreases as the fundamental rises.
    inline double matchedMakeup (double k, double fundamentalHz, bool saw, double sampleRate, double maxGain = 15.85) noexcept
    {
        if (k <= 0.0 || fundamentalHz <= 0.0)
            return 1.0;

        double dry = 0.0, wet = 0.0;
        const auto nyquist = 0.5 * sampleRate;
        const int partials = saw ? static_cast<int> (nyquist / fundamentalHz) : 1;

        for (int h = 1; h <= (partials < 1 ? 1 : (partials > 400 ? 400 : partials)); ++h)
        {
            const auto f = h * fundamentalHz;
            const auto a2 = 1.0 / (static_cast<double> (h) * h);
            dry += a2;
            wet += a2 * std::exp (-2.0 * k * f * f);
        }

        if (wet <= 0.0)
            return maxGain;
        const auto g = std::sqrt (dry / wet);
        return g < 1.0 ? 1.0 : (g > maxGain ? maxGain : g);
    }

    // As matchedMakeup(), for a voice made of partials at fundamental * ratios[i] with
    // amplitudes amps[i] (a moon-system spectrum). Monotonic in the fundamental.
    inline double matchedMakeupPartials (double k, double fundamentalHz, const double* ratios, const double* amps,
                                         int count, double maxGain = 15.85) noexcept
    {
        if (k <= 0.0 || fundamentalHz <= 0.0 || count <= 0)
            return 1.0;

        double dry = 0.0, wet = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const auto f  = fundamentalHz * ratios[i];
            const auto a2 = amps[i] * amps[i];
            dry += a2;
            wet += a2 * std::exp (-2.0 * k * f * f);
        }

        if (wet <= 0.0)
            return maxGain;
        const auto g = std::sqrt (dry / wet);
        return g < 1.0 ? 1.0 : (g > maxGain ? maxGain : g);
    }

    // Width (sigma, in samples) of the filter gaussianImpulse() builds: 0 for the identity.
    inline double gaussianSigmaSamples (double k, double sampleRate, double maxSigmaSamples = 128.0) noexcept
    {
        if (k <= 0.0 || sampleRate <= 0.0)
            return 0.0;

        const auto sigma = std::sqrt (k / (2.0 * kPi * kPi)) * sampleRate;
        if (sigma < 0.25)
            return 0.0;
        return sigma > maxSigmaSamples ? maxSigmaSamples : sigma;
    }

    // The k a Gaussian FIR of width sigmaSamples realises when run at sampleRate. A filter
    // built for one rate behaves differently at another, so compute this at the running rate.
    inline double kForSigmaSamples (double sigmaSamples, double sampleRate) noexcept
    {
        if (sigmaSamples <= 0.0 || sampleRate <= 0.0)
            return 0.0;
        const auto sigmaT = sigmaSamples / sampleRate;
        return 2.0 * kPi * kPi * sigmaT * sigmaT;
    }

    // The k that gaussianImpulse() actually realises at this sample rate: 0 where it
    // returns the identity filter, and smaller than k where the length cap applies.
    // Use this (not the requested k) for anything that must match the real filter.
    inline double effectiveGaussianK (double k, double sampleRate, double maxSigmaSamples = 128.0) noexcept
    {
        if (k <= 0.0 || sampleRate <= 0.0)
            return 0.0;

        auto sigma = std::sqrt (k / (2.0 * kPi * kPi)) * sampleRate;
        if (sigma < 0.25)
            return 0.0;
        if (sigma > maxSigmaSamples)
            sigma = maxSigmaSamples;

        const auto sigmaT = sigma / sampleRate;
        return 2.0 * kPi * kPi * sigmaT * sigmaT;
    }

    // Linear-phase FIR whose magnitude is exp(-k f^2): a sampled Gaussian with
    // sigma_t = sqrt(k / (2 pi^2)). DC gain is 1. Sigma is capped at maxSigmaSamples;
    // below 0.25 samples (loss under about 0.5 dB even at 20 kHz) the result is the identity filter.
    inline std::vector<float> gaussianImpulse (double k, double sampleRate, double maxSigmaSamples = 128.0)
    {
        if (k <= 0.0 || sampleRate <= 0.0)
            return { 1.0f };

        auto sigma = std::sqrt (k / (2.0 * kPi * kPi)) * sampleRate;
        if (sigma < 0.25)
            return { 1.0f };
        if (sigma > maxSigmaSamples)
            sigma = maxSigmaSamples;

        const auto half = static_cast<int> (std::ceil (3.5 * sigma));
        std::vector<float> taps (static_cast<size_t> (2 * half + 1));
        double sum = 0.0;

        for (int n = -half; n <= half; ++n)
        {
            const auto v = std::exp (-0.5 * (n / sigma) * (n / sigma));
            taps[static_cast<size_t> (n + half)] = static_cast<float> (v);
            sum += v;
        }

        for (auto& t : taps)
            t = static_cast<float> (t / sum);

        return taps;
    }
} // namespace ecliptic::atmosphere
