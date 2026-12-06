#include "BodyDatabase.h"

namespace ecliptic
{
    namespace
    {
        std::optional<double> optionalNumber (const juce::var& v)
        {
            if (v.isDouble() || v.isInt() || v.isInt64())
                return static_cast<double> (v);
            return std::nullopt;
        }
    }

    bool BodyDatabase::loadFromJson (const juce::String& jsonText, juce::String& errorOut)
    {
        juce::var root;
        const auto parse = juce::JSON::parse (jsonText, root);

        if (parse.failed())
        {
            errorOut = "bodies.json parse error: " + parse.getErrorMessage();
            return false;
        }

        if (static_cast<int> (root.getProperty ("schema_version", 0)) != 1)
        {
            errorOut = "bodies.json: unsupported schema_version";
            return false;
        }

        const auto* bodyArray = root.getProperty ("bodies", {}).getArray();

        if (bodyArray == nullptr || bodyArray->isEmpty())
        {
            errorOut = "bodies.json: 'bodies' must be a non-empty array";
            return false;
        }

        std::vector<Body> parsedBodies;

        for (const auto& item : *bodyArray)
        {
            Body b;
            b.id                 = item.getProperty ("id", {}).toString();
            b.name               = item.getProperty ("name", {}).toString();
            b.rotationPeriodS    = static_cast<double> (item.getProperty ("rotation_period_s", 0.0));
            b.orbitPeriodS       = static_cast<double> (item.getProperty ("orbit_period_s", 0.0));
            b.parentId           = item.getProperty ("parent_id", {}).toString();
            b.inclinationDeg     = optionalNumber (item.getProperty ("inclination_deg", {}));
            b.surfacePressureBar = optionalNumber (item.getProperty ("surface_pressure_bar", {}));
            b.medium             = item.getProperty ("medium", {}).toString();
            b.speedOfSoundMps    = optionalNumber (item.getProperty ("speed_of_sound_mps", {}));
            b.surfaceTemperatureK = optionalNumber (item.getProperty ("surface_temperature_k", {}));
            b.molarMassKgMol     = optionalNumber (item.getProperty ("molar_mass_kg_mol", {}));
            b.heatCapacityRatio  = optionalNumber (item.getProperty ("heat_capacity_ratio", {}));
            b.absorptionMuEffPaS = optionalNumber (item.getProperty ("absorption_mu_eff_pa_s", {}));
            b.kind               = item.getProperty ("kind", {}).toString();
            b.eccentricity       = optionalNumber (item.getProperty ("eccentricity", {}));
            b.radiusKm           = optionalNumber (item.getProperty ("radius_km", {}));
            b.approximate        = static_cast<bool> (item.getProperty ("approximate", true));

            if (b.id.isEmpty() || b.name.isEmpty() || b.rotationPeriodS <= 0.0 || b.orbitPeriodS <= 0.0)
            {
                errorOut = "bodies.json: invalid body entry '" + b.id + "'";
                return false;
            }

            parsedBodies.push_back (std::move (b));
        }

        std::vector<Resonance> parsedResonances;

        if (const auto* resArray = root.getProperty ("resonances", {}).getArray())
        {
            for (const auto& item : *resArray)
            {
                const auto* ratio = item.getProperty ("ratio", {}).getArray();

                if (ratio == nullptr || ratio->size() != 2)
                    continue;

                Resonance r;
                r.a           = item.getProperty ("a", {}).toString();
                r.b           = item.getProperty ("b", {}).toString();
                r.kind        = item.getProperty ("kind", {}).toString();
                r.numerator   = static_cast<int> (ratio->getReference (0));
                r.denominator = static_cast<int> (ratio->getReference (1));
                parsedResonances.push_back (r);
            }
        }

        std::vector<ResonanceChain> parsedChains;

        if (const auto* chainArray = root.getProperty ("resonance_chains", {}).getArray())
        {
            for (const auto& item : *chainArray)
            {
                const auto* members = item.getProperty ("bodies", {}).getArray();
                const auto* mult    = item.getProperty ("period_multiples", {}).getArray();
                if (members == nullptr || mult == nullptr || members->size() != mult->size())
                    continue;

                ResonanceChain c;
                c.system = item.getProperty ("system", {}).toString();
                for (int i = 0; i < members->size(); ++i)
                {
                    c.bodies.add (members->getReference (i).toString());
                    c.periodMultiples.push_back (static_cast<int> (mult->getReference (i)));
                }
                parsedChains.push_back (std::move (c));
            }
        }

        bodyList      = std::move (parsedBodies);
        resonanceList = std::move (parsedResonances);
        chainList     = std::move (parsedChains);
        return true;
    }

    std::vector<const Body*> BodyDatabase::moonsOf (const juce::String& parentId) const
    {
        std::vector<const Body*> result;
        for (const auto& b : bodyList)
            if (b.kind == "moon" && b.parentId == parentId)
                result.push_back (&b);
        return result;
    }

    int BodyDatabase::chainMultiple (const juce::String& bodyId) const noexcept
    {
        for (const auto& c : chainList)
        {
            const auto i = c.bodies.indexOf (bodyId);
            if (i >= 0)
                return c.periodMultiples[static_cast<size_t> (i)];
        }
        return 0;
    }

    const Body* BodyDatabase::findById (const juce::String& id) const noexcept
    {
        for (const auto& b : bodyList)
            if (b.id == id)
                return &b;

        return nullptr;
    }

    std::optional<double> BodyDatabase::lockRatio (const juce::String& idA, const juce::String& idB,
                                                   const juce::String& kind) const noexcept
    {
        for (const auto& r : resonanceList)
        {
            if (r.kind != kind || r.numerator <= 0 || r.denominator <= 0)
                continue;

            // a completes 'numerator' cycles while b completes 'denominator', so f_b / f_a = den / num.
            if (r.a == idA && r.b == idB)
                return static_cast<double> (r.denominator) / static_cast<double> (r.numerator);

            if (r.a == idB && r.b == idA)
                return static_cast<double> (r.numerator) / static_cast<double> (r.denominator);
        }

        return std::nullopt;
    }

    juce::StringArray BodyDatabase::namesWithAir() const
    {
        juce::StringArray result;

        for (const auto& b : bodyList)
            if (b.air().has_value())
                result.add (b.name);

        return result;
    }

    juce::StringArray BodyDatabase::names() const
    {
        juce::StringArray result;

        for (const auto& b : bodyList)
            result.add (b.name);

        return result;
    }
} // namespace ecliptic
