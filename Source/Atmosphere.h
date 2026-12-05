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
