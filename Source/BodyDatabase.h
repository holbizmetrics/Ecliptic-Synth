#pragma once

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
        bool approximate { true };
    };

    struct Resonance
    {
        juce::String a, b, kind;
        int numerator { 1 };
        int denominator { 1 };
    };

    class BodyDatabase
    {
    public:
        // Parses the bodies.json format (schema_version 1). Returns false and fills
        // errorOut when the document is invalid; the database is left unchanged then.
        bool loadFromJson (const juce::String& jsonText, juce::String& errorOut);

        const std::vector<Body>& bodies() const noexcept { return bodyList; }
        const std::vector<Resonance>& resonances() const noexcept { return resonanceList; }

        const Body* findById (const juce::String& id) const noexcept;

        // Idealized frequency ratio f_B / f_A from a stored resonance between the two
        // bodies, for the given kind ("orbit" or "spin_orbit"). Resonance ratios are
        // stored as cycle counts a:b over the same time span, e.g. Pluto:Neptune 2:3.
        std::optional<double> lockRatio (const juce::String& idA, const juce::String& idB,
                                         const juce::String& kind) const noexcept;
        juce::StringArray names() const;

    private:
        std::vector<Body> bodyList;
        std::vector<Resonance> resonanceList;
    };
} // namespace ecliptic
