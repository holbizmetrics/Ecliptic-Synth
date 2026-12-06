#pragma once

#include "Atmosphere.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

namespace ecliptic
{
    struct Body
    {
        juce::String id;
        juce::String name;
        double rotationPeriodS { 0.0 };
        double orbitPeriodS { 0.0 };
        juce::String parentId;
        std::optional<double> inclinationDeg;
        std::optional<double> surfacePressureBar;
        juce::String medium;               // air, thin_air, ground, gas_giant, vacuum
        std::optional<double> speedOfSoundMps;
        std::optional<double> surfaceTemperatureK;
        std::optional<double> molarMassKgMol;
        std::optional<double> heatCapacityRatio;
        std::optional<double> absorptionMuEffPaS;
        juce::String kind;                 // planet, dwarf_planet, moon
        std::optional<double> eccentricity;
        std::optional<double> radiusKm;
        bool approximate { true };

        // Air properties for the atmosphere stage, when the body has enough data.
        std::optional<atmosphere::Air> air() const
        {
            if (! (surfacePressureBar && surfaceTemperatureK && molarMassKgMol && heatCapacityRatio && absorptionMuEffPaS))
                return std::nullopt;

            atmosphere::Air a;
            a.pressurePa           = *surfacePressureBar * 1.0e5;
            a.temperatureK         = *surfaceTemperatureK;
            a.molarMassKgMol       = *molarMassKgMol;
            a.heatCapacityRatio    = *heatCapacityRatio;
            a.muEffPaS             = *absorptionMuEffPaS;
            a.measuredSpeedOfSound = speedOfSoundMps.value_or (0.0);

            if (! atmosphere::isValid (a))
                return std::nullopt;
            return a;
        }
    };

    struct Resonance
    {
        juce::String a, b, kind;
        int numerator { 1 };
        int denominator { 1 };
    };

    struct ResonanceChain
    {
        juce::String system;
        juce::StringArray bodies;
        std::vector<int> periodMultiples;
    };

    class BodyDatabase
    {
    public:
        // Parses the bodies.json format (schema_version 1). Returns false and fills
        // errorOut when the document is invalid; the database is left unchanged then.
        bool loadFromJson (const juce::String& jsonText, juce::String& errorOut);

        const std::vector<Body>& bodies() const noexcept { return bodyList; }
        const std::vector<Resonance>& resonances() const noexcept { return resonanceList; }
        const std::vector<ResonanceChain>& chains() const noexcept { return chainList; }

        // Moons whose parent is the given body, in database order.
        std::vector<const Body*> moonsOf (const juce::String& parentId) const;

        // Period multiple of a body in a resonance chain of its system, 0 if none.
        int chainMultiple (const juce::String& bodyId) const noexcept;

        const Body* findById (const juce::String& id) const noexcept;

        // Idealized frequency ratio f_B / f_A from a stored resonance between the two
        // bodies, for the given kind ("orbit" or "spin_orbit"). Resonance ratios are
        // stored as cycle counts a:b over the same time span, e.g. Pluto:Neptune 2:3.
        std::optional<double> lockRatio (const juce::String& idA, const juce::String& idB,
                                         const juce::String& kind) const noexcept;
        juce::StringArray names() const;
        juce::StringArray namesWithAir() const;

    private:
        std::vector<Body> bodyList;
        std::vector<Resonance> resonanceList;
        std::vector<ResonanceChain> chainList;
    };
} // namespace ecliptic
