#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

#include <BinaryData.h>

using namespace ecliptic;

namespace
{
    juce::String formatPeriod (double seconds)
    {
        constexpr double day = 86400.0, year = 365.25 * day;

        if (seconds >= 2.0 * year) return juce::String (seconds / year, 1) + " y";
        if (seconds >= 2.0 * day)  return juce::String (seconds / day, 2) + " d";
        return juce::String (seconds / 3600.0, 2) + " h";
    }

    juce::String formatPressure (double pa)
    {
        if (pa >= 1.0e4) return juce::String (pa / 1.0e5, 2) + " bar";
        if (pa >= 1.0e3) return juce::String (pa / 1.0e3, 2) + " kPa";
        return pa < 10.0 ? juce::String (pa, 2) + " Pa" : juce::String (juce::roundToInt (pa)) + " Pa";
    }

    atmosphere::Air earthReferenceAir (const BodyDatabase& db)
    {
        if (const auto* e = db.findById ("earth"))
            if (auto a = e->air())
                return *a;

        return { 101325.0, 288.0, 0.02897, 1.40, 3.4e-5, 343.0 };
    }

    // "3:2" for 1.5, or the decimal when no small ratio matches.
    juce::String formatRatio (double r)
    {
        for (int den = 1; den <= 12; ++den)
        {
            const auto num = std::round (r * den);
            if (num >= 1.0 && std::abs (num / den - r) < 1e-9)
                return juce::String (static_cast<int> (num)) + ":" + juce::String (den);
        }

        return juce::String (r, 4);
    }
}

EclipticAudioProcessor::EclipticAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      database (loadEmbeddedDatabase()),
      state (*this, nullptr, "EclipticState", createParameterLayout())
{
    for (const auto& b : database.bodies())
        if (b.air().has_value())
            airBodies.push_back (&b);

    // Each body's moon system, prepared once so the audio thread only copies it.
    for (const auto& b : database.bodies())
    {
        spectrum::Input in;
        auto moons = database.moonsOf (b.id);
        if (moons.size() > static_cast<size_t> (spectrum::kMaxPartials))
            moons.resize (static_cast<size_t> (spectrum::kMaxPartials));

        for (size_t i = 0; i < moons.size(); ++i)
            in.moons[i] = spectrum::Moon { moons[i]->orbitPeriodS, moons[i]->radiusKm.value_or (1.0),
                                           database.chainMultiple (moons[i]->id), static_cast<int> (i) };
        in.count = static_cast<int> (moons.size());
        systemInputs.push_back (in);
        systemMoons.push_back (std::move (moons));
    }

    startTimerHz (20);
}

BodyDatabase EclipticAudioProcessor::loadEmbeddedDatabase()
{
    BodyDatabase db;
    juce::String error;
    const juce::String json (BinaryData::bodies_json, static_cast<size_t> (BinaryData::bodies_jsonSize));

    if (! db.loadFromJson (json, error))
        jassertfalse; // The embedded bodies.json is broken; run tools/pipeline/validate_bodies.py.

    return db;
}

const std::vector<EclipticAudioProcessor::Preset>& EclipticAudioProcessor::presets()
{
    static const std::vector<Preset> list {
        // The three listening tests come first.
        { "Test 1: Pluto : Neptune drone (raw ratio)", "pluto",  "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      true, nullptr, 10.0f },
        { "Test 2: Haumea : Eris spin (playable)",     "haumea", "eris",    0, static_cast<int> (pitch::PitchMode::Playable),      true, nullptr, 10.0f },
        { "Test 2b: Haumea plays, Eris holds",         "haumea", "eris",    0, static_cast<int> (pitch::PitchMode::Playable),      true, nullptr, 10.0f, true },
        { "Test 3: Haumea : Eris in Pluto air (10 m)", "haumea", "eris",    0, static_cast<int> (pitch::PitchMode::Playable),      true, "pluto", 10.0f },
        { "Pluto : Neptune (3:2 lock)",                "pluto",  "neptune", 1, static_cast<int> (pitch::PitchMode::ResonanceLock), true, nullptr, 10.0f },
        { "Pluto : Neptune (playable)",                "pluto",  "neptune", 1, static_cast<int> (pitch::PitchMode::Playable),      true, nullptr, 10.0f },
        { "Haumea : Eris in Mars air (50 m)",          "haumea", "eris",    0, static_cast<int> (pitch::PitchMode::Playable),      true, "mars",  50.0f },

        // Moon systems: each moon's orbital frequency is one partial of voice A.
        { "Moons: Pluto system (measured)",            "pluto",   "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      false, nullptr, 10.0f, false, 1, 0, 0, 0.7f, 0.0f },
        { "Moons: Pluto system (resonance lock)",      "pluto",   "neptune", 1, static_cast<int> (pitch::PitchMode::ResonanceLock), false, nullptr, 10.0f, false, 1, 0, 0, 0.7f, 0.0f },
        { "Moons: Pluto chord over Neptune drone",     "pluto",   "neptune", 1, static_cast<int> (pitch::PitchMode::ResonanceLock), false, nullptr, 10.0f, true,  1, 0, 0, 0.6f, 0.3f },
        { "Moons: Jupiter, Galilean moons",            "jupiter", "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      false, nullptr, 10.0f, false, 1, 0, 0, 0.7f, 0.0f },
        { "Moons: Uranus",                             "uranus",  "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      false, nullptr, 10.0f, false, 1, 0, 0, 0.7f, 0.0f },
        { "Moons: Saturn, by size",                    "saturn",  "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      false, nullptr, 10.0f, false, 1, 0, 1, 0.7f, 0.0f },

        // Kepler motion: each voice's pitch follows its body's real orbital speed curve.
        { "Kepler: Eris swoops (e = 0.44)",            "eris",    "dysnomia", 1, static_cast<int> (pitch::PitchMode::RawRatio),     true,  nullptr, 10.0f, false, 0, 0, 0, 0.7f, 0.0f, 1.0f, 6.0f },
        { "Kepler: Pluto swoops, Neptune steady",      "pluto",   "neptune", 1, static_cast<int> (pitch::PitchMode::RawRatio),      true,  nullptr, 10.0f, false, 0, 0, 0, 0.5f, 0.5f, 0.6f, 8.0f },
        { "Kepler: Pluto's moon chord on its orbit",   "pluto",   "neptune", 1, static_cast<int> (pitch::PitchMode::ResonanceLock), false, nullptr, 10.0f, false, 1, 0, 0, 0.7f, 0.0f, 0.4f, 10.0f },
    };
    return list;
}

juce::AudioProcessorValueTreeState::ParameterLayout EclipticAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto bodyNames = database.names();
    if (bodyNames.isEmpty())
        bodyNames.add ("None");

    const auto pluto   = jmax (0, bodyNames.indexOf ("Pluto"));
    const auto neptune = jmax (0, bodyNames.indexOf ("Neptune"));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::bodyA, 1 }, "Body A", bodyNames, pluto));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::bodyB, 1 }, "Body B", bodyNames, neptune));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::periodSource, 1 }, "Period source",
                                                        StringArray { "Rotation", "Orbit" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::pitchMode, 1 }, "Pitch mode",
                                                        StringArray { "Playable", "Raw ratio", "Resonance lock" }, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { param::keyTranspose, 1 }, "Key transpose (C4 = data pitch)", true));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { param::octaveOffset, 1 }, "Octave offset", -4, 4, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { param::inclination, 1 }, "Inclination detune (design)", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::masterTune, 1 }, "Master tune (A4)",
                                                       NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::waveformA, 1 }, "Waveform A",
                                                        StringArray { "Sine", "Saw" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::waveformB, 1 }, "Waveform B",
                                                        StringArray { "Sine", "Saw" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::levelA, 1 }, "Level A",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::levelB, 1 }, "Level B",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::sourceA, 1 }, "Voice A plays",
                                                        StringArray { "Single tone (spin/orbit)", "Moon system (body A's moons)" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::sourceB, 1 }, "Voice B plays",
                                                        StringArray { "Single tone (spin/orbit)", "Moon system (body B's moons)" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::moonWeights, 1 }, "Moon loudness",
                                                        StringArray { "Equal (design)", "By size (radius)" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::keysPlay, 1 }, "Keys play",
                                                        StringArray { "Both voices (parallel)", "A only, B holds" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::stereoSpread, 1 }, "Stereo spread (A left, B right)",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.6f));

    NormalisableRange<float> orbitTimeRange (0.5f, 60.0f, 0.0f);
    orbitTimeRange.setSkewForCentre (8.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::keplerDepth, 1 }, "Kepler depth (orbital speed -> pitch)",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::keplerTime, 1 }, "Kepler orbit time (s, design)",
                                                       orbitTimeRange, 8.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::keplerTarget, 1 }, "Kepler applies to",
                                                        StringArray { "Both voices", "A only", "B only" }, 0));

    auto airNames = database.namesWithAir();
    if (airNames.isEmpty())
        airNames.add ("None");

    NormalisableRange<float> distanceRange (0.5f, 200.0f, 0.0f);
    distanceRange.setSkewForCentre (10.0f);

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { param::atmosphereOn, 1 }, "Atmosphere", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::airOf, 1 }, "Air of", airNames,
                                                        jmax (0, airNames.indexOf ("Mars"))));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::distance, 1 }, "Listener distance (m)",
                                                       distanceRange, 10.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::levelMode, 1 }, "Atmosphere level",
                                                        StringArray { "Matched to dry (A/B)", "Physical (impedance)" }, 0));
    return layout;
}

const Body* EclipticAudioProcessor::bodyFor (const char* paramId) const
{
    const auto& bodies = database.bodies();
    if (bodies.empty())
        return nullptr;

    const auto index = juce::jlimit (0, static_cast<int> (bodies.size()) - 1,
                                     static_cast<int> (state.getRawParameterValue (paramId)->load()));
    return &bodies[static_cast<size_t> (index)];
}

double EclipticAudioProcessor::keplerFactor (int voice, double phase) const
{
    const auto depth = static_cast<double> (state.getRawParameterValue (param::keplerDepth)->load());
    const auto target = static_cast<int> (state.getRawParameterValue (param::keplerTarget)->load());
    if (depth <= 0.0 || (target == 1 && voice != 0) || (target == 2 && voice != 1))
        return 1.0;

    const auto* body = bodyFor (voice == 0 ? param::bodyA : param::bodyB);
    const auto e = body != nullptr ? body->eccentricity.value_or (0.0) : 0.0;
    return kepler::pitchFactor (phase, juce::jlimit (0.0, 0.99, e), depth);
}

const Body* EclipticAudioProcessor::airBody() const
{
    if (airBodies.empty())
        return nullptr;

    const auto index = juce::jlimit (0, static_cast<int> (airBodies.size()) - 1,
                                     static_cast<int> (state.getRawParameterValue (param::airOf)->load()));
    return airBodies[static_cast<size_t> (index)];
}

bool EclipticAudioProcessor::atmosphereActive() const
{
    const auto* body = airBody();
    return state.getRawParameterValue (param::atmosphereOn)->load() >= 0.5f
        && body != nullptr && body->air().has_value();
}

void EclipticAudioProcessor::updateAirFilter()
{
    const auto sr = preparedSampleRate.load();
    if (sr <= 0.0)
        return;

    const auto* body = airBody();
    const auto air = body != nullptr ? body->air() : std::nullopt;
    const auto d = static_cast<double> (state.getRawParameterValue (param::distance)->load());

    const auto signature = (body != nullptr ? body->id : juce::String ("none")) + "|" + juce::String (d, 3) + "|" + juce::String (sr);
    if (signature == irSignature && ! airFilterDirty.load())
        return;

    const auto taps = air ? atmosphere::gaussianImpulse (atmosphere::gaussianK (*air, d), sr)
                          : std::vector<float> { 1.0f };

    // If the audio thread has not taken the previous update yet, try again on the next tick.
    // Tag the coefficients with their width in samples. The audio thread turns that into
    // the k the filter really realises at the rate it is running at (after a sample-rate
    // change the old filter keeps running for a moment), so the matched-level gain always
    // fits the filter that is actually processing.
    const auto sigmaSamples = air ? atmosphere::gaussianSigmaSamples (atmosphere::gaussianK (*air, d), sr) : 0.0;

    if (airFilter.publish (taps, sigmaSamples))
    {
        irSignature = signature;
        airFilterDirty = false;
        irTaps = static_cast<int> (taps.size());
    }
}

void EclipticAudioProcessor::rebuildAirFilterNow()
{
    irSignature = {};
    airFilterDirty = true;
    updateAirFilter();

    // Take the swap immediately by running one silent block through the filter.
    if (airFilter.hasPendingSwap())
    {
        float silenceL[1] = { 0.0f }, silenceR[1] = { 0.0f };
        airFilter.process (silenceL, silenceR, 1);
        airFilter.reset();
    }
}

std::optional<double> EclipticAudioProcessor::currentLockRatio() const
{
    const auto* a = bodyFor (param::bodyA);
    const auto* b = bodyFor (param::bodyB);
    if (a == nullptr || b == nullptr)
        return std::nullopt;

    const bool orbit = state.getRawParameterValue (param::periodSource)->load() >= 0.5f;
    return database.lockRatio (a->id, b->id, orbit ? "orbit" : "spin_orbit");
}

pitch::PairTones EclipticAudioProcessor::computeTones (double transposeSemitones) const
{
    const auto* a = bodyFor (param::bodyA);
    const auto* b = bodyFor (param::bodyB);
    if (a == nullptr || b == nullptr)
        return {};

    const bool orbit = state.getRawParameterValue (param::periodSource)->load() >= 0.5f;
    const auto mode  = static_cast<pitch::PitchMode> (static_cast<int> (state.getRawParameterValue (param::pitchMode)->load()));

    pitch::PairInput in;
    in.periodA = orbit ? a->orbitPeriodS : a->rotationPeriodS;
    in.periodB = orbit ? b->orbitPeriodS : b->rotationPeriodS;
    in.mode = mode;
    in.lockRatioBOverA = currentLockRatio().value_or (0.0);
    in.a4Hz = state.getRawParameterValue (param::masterTune)->load();
    in.transposeSemitones = transposeSemitones
                          + 12.0 * state.getRawParameterValue (param::octaveOffset)->load();

    auto tones = pitch::computePair (in);

    // "A only, B holds": B stays on its data pitch (octave offset still applies) while keys move A.
    if (state.getRawParameterValue (param::keysPlay)->load() >= 0.5f)
    {
        auto held = in;
        held.transposeSemitones = 12.0 * state.getRawParameterValue (param::octaveOffset)->load();
        tones.hzB = pitch::computePair (held).hzB;
    }

    // Inclination detune is a design mapping. It would corrupt a measured or locked
    // ratio, so it only applies in Playable mode.
    if (mode == pitch::PitchMode::Playable && state.getRawParameterValue (param::inclination)->load() >= 0.5f)
    {
        if (a->inclinationDeg) tones.hzA = pitch::applyCents (tones.hzA, pitch::inclinationDetuneCents (*a->inclinationDeg));
        if (b->inclinationDeg) tones.hzB = pitch::applyCents (tones.hzB, pitch::inclinationDetuneCents (*b->inclinationDeg));
    }

    return tones;
}

EclipticAudioProcessor::VoiceShape EclipticAudioProcessor::computeVoiceShape (int voice, double transposeSemitones) const
{
    VoiceShape shape;
    const auto* idParam  = voice == 0 ? param::bodyA : param::bodyB;
    const auto* srcParam = voice == 0 ? param::sourceA : param::sourceB;
    const auto& bodies = database.bodies();

    const auto index = bodies.empty() ? -1
                     : juce::jlimit (0, static_cast<int> (bodies.size()) - 1, static_cast<int> (state.getRawParameterValue (idParam)->load()));
    const bool wantsSpectrum = state.getRawParameterValue (srcParam)->load() >= 0.5f;

    if (wantsSpectrum && index >= 0 && systemInputs[static_cast<size_t> (index)].count > 0)
    {
        auto in = systemInputs[static_cast<size_t> (index)];
        in.mode    = static_cast<pitch::PitchMode> (static_cast<int> (state.getRawParameterValue (param::pitchMode)->load()));
        in.weights = state.getRawParameterValue (param::moonWeights)->load() >= 0.5f ? spectrum::Weights::BySize : spectrum::Weights::Equal;
        in.a4Hz    = state.getRawParameterValue (param::masterTune)->load();

        const auto octave = 12.0 * state.getRawParameterValue (param::octaveOffset)->load();
        const bool bHolds = state.getRawParameterValue (param::keysPlay)->load() >= 0.5f;
        in.transposeSemitones = (voice == 1 && bHolds) ? octave : transposeSemitones + octave;

        const auto sr = preparedSampleRate.load() > 0.0 ? preparedSampleRate.load() : 48000.0;
        // Kepler can raise pitch by up to its perihelion factor: keep the raised partials below the limit too.
        in.maxHz = juce::jmin (20000.0, 0.45 * sr) / keplerFactor (voice, 0.0);

        shape.detail = spectrum::compute (in);
        shape.isSpectrum = true;
        shape.count = shape.detail.count;
        if (shape.count > 0)
        {
            shape.fundamentalHz = shape.detail.partials[0].hz;
            for (int i = 0; i < shape.count; ++i)
            {
                shape.ratios[static_cast<size_t> (i)] = shape.detail.partials[static_cast<size_t> (i)].hz / shape.fundamentalHz;
                shape.amps[static_cast<size_t> (i)]   = shape.detail.partials[static_cast<size_t> (i)].amp;
            }
        }
        return shape;
    }

    const auto tones = computeTones (transposeSemitones);
    shape.fundamentalHz = voice == 0 ? tones.hzA : tones.hzB;
    shape.count = 1;
    shape.ratios[0] = 1.0;
    shape.amps[0] = 1.0;
    return shape;
}

juce::String EclipticAudioProcessor::describeMapping() const
{
    const auto* a = bodyFor (param::bodyA);
    const auto* b = bodyFor (param::bodyB);
    if (a == nullptr || b == nullptr)
        return "No body data loaded.";

    const bool orbit  = state.getRawParameterValue (param::periodSource)->load() >= 0.5f;
    const auto mode   = static_cast<pitch::PitchMode> (static_cast<int> (state.getRawParameterValue (param::pitchMode)->load()));
    const auto tones  = computeTones (0.0);
    const auto lock   = currentLockRatio();
    const auto source = juce::String (orbit ? "orbit" : "spin");
    const auto offset = static_cast<int> (state.getRawParameterValue (param::octaveOffset)->load());

    juce::StringArray lines;

    switch (mode)
    {
        case pitch::PitchMode::Playable:
            lines.add ("PLAYABLE: each voice shifted on its own, then quantized. Keeps note names, not the measured ratio.");
            break;
        case pitch::PitchMode::RawRatio:
            lines.add ("RAW RATIO: one shared octave shift. The interval you hear is the measured ratio.");
            break;
        case pitch::PitchMode::ResonanceLock:
            lines.add (lock ? "RESONANCE LOCK: B snapped to the idealized resonance; A stays measured."
                            : "RESONANCE LOCK: no stored resonance for this pair, so this is the raw ratio.");
            break;
    }

    const auto periodA = orbit ? a->orbitPeriodS : a->rotationPeriodS;
    const auto periodB = orbit ? b->orbitPeriodS : b->rotationPeriodS;

    const bool inclinationOn = mode == pitch::PitchMode::Playable
                            && state.getRawParameterValue (param::inclination)->load() >= 0.5f;

    // Steps between the shifted data frequency and the final pitch, in order.
    auto finalSteps = [&] (bool isB, const Body& body)
    {
        juce::StringArray steps;
        if (mode == pitch::PitchMode::Playable)                  steps.add ("quantized");
        if (isB && tones.locked)                                 steps.add ("locked " + formatRatio (*lock) + " to A");
        if (inclinationOn && body.inclinationDeg.has_value())    steps.add ("inclination detune");
        if (offset != 0)                                         steps.add ("octave offset " + juce::String (offset));
        return steps.isEmpty() ? juce::String ("unchanged") : steps.joinIntoString (", ");
    };

    auto voiceLine = [&] (const juce::String& tag, const Body& body, double period, int octaves,
                          double shifted, double finalHz, bool isB)
    {
        return tag + ": " + body.name + " " + source + " P = " + formatPeriod (period)
             + "  |  2^" + juce::String (octaves) + " / P = " + juce::String (shifted, 2) + " Hz"
             + "  |  final " + juce::String (finalHz, 2) + " Hz (" + finalSteps (isB, body) + ")";
    };

    // A moon-system voice: list each partial with its moon, period, ratio and what changed it.
    auto spectrumLines = [&] (const juce::String& tag, int voice, const Body& body)
    {
        const auto shape = computeVoiceShape (voice, 0.0);
        const auto& moons = systemMoons[static_cast<size_t> (std::distance (database.bodies().data(), &body))];
        const auto weights = state.getRawParameterValue (param::moonWeights)->load() >= 0.5f ? "by size (radius)" : "equal (design)";

        lines.add (tag + ": " + body.name + " MOON SYSTEM, " + juce::String (shape.count) + " partials, one shared shift 2^"
                   + juce::String (shape.detail.octaves) + ", loudness " + weights
                   + (shape.detail.dropped > 0 ? ", " + juce::String (shape.detail.dropped) + " above hearing dropped" : juce::String()));

        juce::StringArray parts;
        for (int i = 0; i < shape.count; ++i)
        {
            const auto& p = shape.detail.partials[static_cast<size_t> (i)];
            const auto* m = moons[static_cast<size_t> (p.sourceIndex)];
            const auto centsFromBase = 1200.0 * std::log2 (p.hz / shape.fundamentalHz);
            parts.add (m->name + " " + formatPeriod (m->orbitPeriodS) + " -> " + juce::String (p.hz, 1) + " Hz ("
                       + juce::String (juce::roundToInt (centsFromBase)) + "c" + (p.locked ? ", locked" : "") + ")");
        }
        lines.add ("   " + parts.joinIntoString ("  |  "));
    };

    const bool aSpectrum = computeVoiceShape (0, 0.0).isSpectrum;
    const bool bSpectrum = computeVoiceShape (1, 0.0).isSpectrum;

    if (aSpectrum) spectrumLines ("A", 0, *a);
    else           lines.add (voiceLine ("A", *a, periodA, tones.octavesA, tones.shiftedA, tones.hzA, false));
    if (bSpectrum) spectrumLines ("B", 1, *b);
    else           lines.add (voiceLine ("B", *b, periodB, tones.octavesB, tones.shiftedB, tones.hzB, true));

    for (int v = 0; v < 2; ++v)
    {
        const auto* src = v == 0 ? param::sourceA : param::sourceB;
        const auto& body = v == 0 ? *a : *b;
        if (state.getRawParameterValue (src)->load() >= 0.5f && ! (v == 0 ? aSpectrum : bSpectrum))
            lines.add (juce::String (v == 0 ? "A" : "B") + ": " + body.name + " has no moons in the database, so this voice plays its single tone.");
    }
    lines.add (state.getRawParameterValue (param::keysPlay)->load() >= 0.5f
                   ? "Final pitch is at C4. Keys move A; B holds its data pitch as a drone."
                   : "Final pitch is at C4. Keys move both voices together (parallel interval).");

    const auto measured = periodA / periodB;   // f_B / f_A
    juce::String ratioLine = "B/A heard " + juce::String (tones.hzB / tones.hzA, 4)
                           + "  |  measured " + juce::String (measured, 4);
    if (lock)
        ratioLine += "  |  resonance " + formatRatio (*lock) + " ("
                   + juce::String (pitch::centsBetween (*lock, measured), 1) + " cents from measured)";
    lines.add (ratioLine);

    if (inclinationOn)
        lines.add ("Inclination detune ON: design mapping (up to 50 cents at 90 deg), not a measurement.");

    if (! tones.inAudibleRange)
        lines.add ("WARNING: these two are too far apart to hear at one shared shift. Try Playable mode.");

    // Kepler
    {
        const auto depth = static_cast<double> (state.getRawParameterValue (param::keplerDepth)->load());
        if (depth <= 0.0)
        {
            lines.add ("KEPLER: off (depth 0).");
        }
        else
        {
            const auto orbitSeconds = static_cast<double> (state.getRawParameterValue (param::keplerTime)->load());
            const auto phase = keplerPhaseShown.load();
            juce::StringArray parts;
            for (int v = 0; v < 2; ++v)
            {
                const auto* body = v == 0 ? a : b;
                const auto e = body->eccentricity.value_or (0.0);
                const auto swing = 12.0 * std::log2 (kepler::perihelionSpeedRatio (juce::jlimit (0.0, 0.99, e))) * depth;
                if (std::abs (keplerFactor (v, 0.0) - 1.0) > 1.0e-12 || std::abs (keplerFactor (v, 0.5) - 1.0) > 1.0e-12)
                    parts.add (juce::String (v == 0 ? "A " : "B ") + body->name + " e = " + juce::String (e, 3)
                               + ": +/-" + juce::String (swing, 1) + " semitones, now " + juce::String (12.0 * std::log2 (keplerFactor (v, phase)), 1));
                else
                    parts.add (juce::String (v == 0 ? "A" : "B") + " not modulated" + (body->eccentricity ? "" : " (no eccentricity data)"));
            }
            const auto realOrbitS = a->orbitPeriodS;
            lines.add ("KEPLER: orbital speed bends pitch (real speed curve from the eccentricity; depth is design)  |  " + parts.joinIntoString ("  |  "));
            lines.add ("   one orbit = " + juce::String (orbitSeconds, 1) + " s (design time scale; " + a->name + "'s real orbit "
                       + formatPeriod (realOrbitS) + ", sped up about " + juce::String (realOrbitS / orbitSeconds, 2, true) + "x)"
                       + "  |  orbit phase " + juce::String (juce::roundToInt (phase * 100.0)) + "% (0 = perihelion)");
        }
    }

    // Atmosphere
    if (state.getRawParameterValue (param::atmosphereOn)->load() < 0.5f)
    {
        lines.add ("ATMOSPHERE: off (dry source).");
    }
    else if (const auto* airB = airBody(); airB != nullptr && airB->air())
    {
        const auto air = *airB->air();
        const auto d   = static_cast<double> (state.getRawParameterValue (param::distance)->load());
        const auto kModel = atmosphere::gaussianK (air, d);
        const auto k   = atmosphere::effectiveGaussianK (kModel, juce::jmax (1.0, preparedSampleRate.load()));
        const bool lengthCapped = kModel > 0.0 && k > 0.0 && k < 0.999 * kModel;
        const bool computedC = air.measuredSpeedOfSound <= 0.0;

        lines.add ("ATMOSPHERE: " + airB->name + " air at " + juce::String (d, 1) + " m  |  p = " + formatPressure (air.pressurePa)
                   + ", T = " + juce::String (juce::roundToInt (air.temperatureK)) + " K, c = " + juce::String (juce::roundToInt (atmosphere::speedOfSound (air)))
                   + " m/s" + (computedC ? " (computed)" : " (measured)"));

        const auto fc = atmosphere::halfPowerHz (k);
        lines.add ("  -3 dB at " + (fc > 20000.0 ? juce::String ("> 20 kHz") : juce::String (juce::roundToInt (fc)) + " Hz")
                   + "  |  loss at A's pitch " + juce::String (atmosphere::attenuationDb (k, tones.hzA), 1)
                   + " dB, at B's " + juce::String (atmosphere::attenuationDb (k, tones.hzB), 1) + " dB"
                   + "  |  filter " + juce::String (irTaps.load()) + " taps, delay "
                   + juce::String (1000.0 * (irTaps.load() - 1) / 2.0 / juce::jmax (1.0, preparedSampleRate.load()), 1) + " ms"
                   + (lengthCapped ? "  |  filter length capped: model -3 dB point "
                                     + juce::String (juce::roundToInt (atmosphere::halfPowerHz (kModel))) + " Hz" : juce::String()));
        lines.add ("  Model: classical absorption (viscosity + heat conduction) from the stored air data. Molecular relaxation"
                   " is not modelled yet, so losses on Earth and Mars are underestimated.");

        if (state.getRawParameterValue (param::levelMode)->load() >= 0.5f)
            lines.add ("  Level: PHYSICAL (impedance only): " + juce::String (atmosphere::impedanceLevelDb (air, earthReferenceAir (database)), 1)
                       + " dB vs the same source on Earth (floor -80 dB).");
        else
        {
            const auto gA = atmosphere::matchedMakeup (k, tones.hzA, state.getRawParameterValue (param::waveformA)->load() >= 0.5f, juce::jmax (1.0, preparedSampleRate.load()));
            const auto gB = atmosphere::matchedMakeup (k, tones.hzB, state.getRawParameterValue (param::waveformB)->load() >= 0.5f, juce::jmax (1.0, preparedSampleRate.load()));
            const bool capped = gA >= 15.84 || gB >= 15.84;
            lines.add ("  Level: MATCHED per voice for fair A/B listening (a design choice, not physics): makeup A +"
                       + juce::String (juce::Decibels::gainToDecibels (gA), 1) + " dB, B +" + juce::String (juce::Decibels::gainToDecibels (gB), 1) + " dB"
                       + (capped ? " (capped at +24 dB, so quieter than dry)" : ""));
        }
    }
    else
    {
        lines.add ("ATMOSPHERE: on, but no air data for this world, so the sound passes through unchanged.");
    }

    return lines.joinIntoString ("\n");
}

int EclipticAudioProcessor::getNumPrograms()
{
    return static_cast<int> (presets().size());
}

const juce::String EclipticAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets()[static_cast<size_t> (index)].name : "";
}

void EclipticAudioProcessor::setParam (const char* id, float plainValue)
{
    if (auto* p = state.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void EclipticAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;

    currentProgram = index;
    const auto& p = presets()[static_cast<size_t> (index)];

    auto indexOfId = [this] (const char* id)
    {
        const auto& bodies = database.bodies();
        for (size_t i = 0; i < bodies.size(); ++i)
            if (bodies[i].id == id)
                return static_cast<int> (i);
        return 0;
    };

    setParam (param::bodyA, static_cast<float> (indexOfId (p.bodyA)));
    setParam (param::bodyB, static_cast<float> (indexOfId (p.bodyB)));
    setParam (param::periodSource, static_cast<float> (p.periodSource));
    setParam (param::pitchMode, static_cast<float> (p.pitchMode));
    setParam (param::waveformA, p.saw ? 1.0f : 0.0f);
    setParam (param::waveformB, p.saw ? 1.0f : 0.0f);
    setParam (param::atmosphereOn, p.airOf != nullptr ? 1.0f : 0.0f);
    setParam (param::distance, p.distanceM);
    setParam (param::keysPlay, p.bHolds ? 1.0f : 0.0f);
    setParam (param::sourceA, static_cast<float> (p.sourceA));
    setParam (param::sourceB, static_cast<float> (p.sourceB));
    setParam (param::moonWeights, static_cast<float> (p.moonWeights));
    setParam (param::levelA, p.levelA);
    setParam (param::levelB, p.levelB);
    setParam (param::keplerDepth, p.keplerDepth);
    setParam (param::keplerTime, p.keplerTime);
    setParam (param::keplerTarget, 0.0f);

    if (p.airOf != nullptr)
    {
        const auto airNames = database.namesWithAir();
        if (const auto* b = database.findById (p.airOf))
            setParam (param::airOf, static_cast<float> (juce::jmax (0, airNames.indexOf (b->name))));
    }
}

void EclipticAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    gate.reset (sampleRate, 0.05);
    freqA.reset (sampleRate, 0.03);
    freqB.reset (sampleRate, 0.03);

    const auto shapeA = computeVoiceShape (0, transposeSemis.load());
    const auto shapeB = computeVoiceShape (1, transposeSemis.load());
    freqA.setCurrentAndTargetValue (juce::jlimit (1.0, 20000.0, shapeA.count > 0 ? shapeA.fundamentalHz : 220.0));
    freqB.setCurrentAndTargetValue (juce::jlimit (1.0, 20000.0, shapeB.count > 0 ? shapeB.fundamentalHz : 220.0));
    for (auto& v : partialPhases)
        v.fill (0.0);

    phaseA = phaseB = 0.0;
    heldNotes.clear();
    heldNotes.reserve (128);

    maxBlock = juce::jmax (1, samplesPerBlock);
    voices.setSize (2, maxBlock);
    airWasOn = false;

    // Hosts may call this on the audio thread. The filter only clears its own history
    // here; new coefficients for this rate arrive from the message thread lock-free.
    airFilter.reset();
    airFilterDirty = true;
    preparedSampleRate = sampleRate;
}

void EclipticAudioProcessor::releaseResources()
{
    preparedSampleRate = 0.0;          // processBlock outputs silence until prepared again
}

bool EclipticAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void EclipticAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // A host may call this before prepareToPlay (or after releaseResources): output silence.
    if (preparedSampleRate.load() <= 0.0 || voices.getNumChannels() < 2 || voices.getNumSamples() < maxBlock)
    {
        buffer.clear();
        return;
    }

    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();

        if (msg.isNoteOn())
        {
            if (heldNotes.size() < 128) // stays within the reserved capacity: no allocation here
                heldNotes.push_back (msg.getNoteNumber());
        }
        else if (msg.isNoteOff())
        {
            const auto it = std::find (heldNotes.rbegin(), heldNotes.rend(), msg.getNoteNumber());
            if (it != heldNotes.rend())
                heldNotes.erase (std::next (it).base());
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            heldNotes.clear();
        }
    }

    // Last-note priority. The transpose is kept after release so the tail does not jump.
    if (! heldNotes.empty())
        transposeSemis = state.getRawParameterValue (param::keyTranspose)->load() >= 0.5f
                       ? static_cast<double> (heldNotes.back() - 60) : 0.0;

    gate.setTargetValue (heldNotes.empty() ? 0.0f : 1.0f);

    const auto shapeA = computeVoiceShape (0, transposeSemis.load());
    const auto shapeB = computeVoiceShape (1, transposeSemis.load());
    if (shapeA.count > 0) freqA.setTargetValue (juce::jlimit (1.0, 20000.0, shapeA.fundamentalHz));
    if (shapeB.count > 0) freqB.setTargetValue (juce::jlimit (1.0, 20000.0, shapeB.fundamentalHz));

    const auto levelA = state.getRawParameterValue (param::levelA)->load();
    const auto levelB = state.getRawParameterValue (param::levelB)->load();
    const bool sawA   = state.getRawParameterValue (param::waveformA)->load() >= 0.5f;
    const bool sawB   = state.getRawParameterValue (param::waveformB)->load() >= 0.5f;
    const auto numCh  = buffer.getNumChannels();

    auto osc = [] (double phase, double dt, bool saw)
    {
        return saw ? osc::blepSaw (phase, dt) : osc::sine (phase);
    };

    // One sample of a voice: a single tone, or the sum of a moon system's sine partials
    // (amplitudes sum to 1, each partial with its own phase).
    auto voiceSample = [this, &osc] (int voice, const VoiceShape& shape, double phase, double dt, bool saw)
    {
        if (! shape.isSpectrum)
            return osc (phase, dt, saw);

        auto& phases = partialPhases[static_cast<size_t> (voice)];
        double sum = 0.0;
        for (int p = 0; p < shape.count; ++p)
        {
            auto& ph = phases[static_cast<size_t> (p)];
            sum += shape.amps[static_cast<size_t> (p)] * osc::sine (ph);
            ph += dt * shape.ratios[static_cast<size_t> (p)];
            ph -= std::floor (ph);
        }
        return sum;
    };

    // Constant-power pan: spread 0 puts both voices in the centre, 1 puts A hard left and B hard right.
    const auto spread = static_cast<double> (state.getRawParameterValue (param::stereoSpread)->load());
    const auto angleA = juce::MathConstants<double>::halfPi * 0.5 * (1.0 - spread);   // 0 = left, pi/2 = right
    const auto angleB = juce::MathConstants<double>::halfPi * 0.5 * (1.0 + spread);
    const float gainAL = static_cast<float> (std::cos (angleA)), gainAR = static_cast<float> (std::sin (angleA));
    const float gainBL = static_cast<float> (std::cos (angleB)), gainBR = static_cast<float> (std::sin (angleB));

    const bool airOn = atmosphereActive();
    const bool physical = state.getRawParameterValue (param::levelMode)->load() >= 0.5f;
    float physicalGain = 1.0f;

    if (airOn && physical)
    {
        const auto db = atmosphere::impedanceLevelDb (*airBody()->air(), earthReferenceAir (database));
        physicalGain = juce::Decibels::decibelsToGain (static_cast<float> (juce::jmax (-80.0, db)));   // floor at -80 dB, not silence
    }

    const auto total = buffer.getNumSamples();

    for (int start = 0; start < total; start += maxBlock)
    {
        const auto n = juce::jmin (maxBlock, total - start);
        auto* va = voices.getWritePointer (0);
        auto* vb = voices.getWritePointer (1);
        const auto fStartA = freqA.getCurrentValue(), fStartB = freqB.getCurrentValue();

        // Kepler: orbital speed bends each voice's pitch; interpolated linearly across the chunk.
        const auto orbitSeconds = static_cast<double> (state.getRawParameterValue (param::keplerTime)->load());
        const auto phaseEnd = keplerPhase + n / (juce::jmax (0.1, orbitSeconds) * currentSampleRate);
        const auto kA0 = keplerFactor (0, keplerPhase), kA1 = keplerFactor (0, phaseEnd);
        const auto kB0 = keplerFactor (1, keplerPhase), kB1 = keplerFactor (1, phaseEnd);
        keplerPhase = phaseEnd - std::floor (phaseEnd);
        keplerPhaseShown = keplerPhase;

        for (int i = 0; i < n; ++i)
        {
            const auto g  = static_cast<double> (gate.getNextValue());
            const auto t  = (i + 0.5) / n;
            const auto nyquistGuard = 0.45 * currentSampleRate;
            const auto fa = juce::jmin (nyquistGuard, freqA.getNextValue() * (kA0 + t * (kA1 - kA0)));
            const auto fb = juce::jmin (nyquistGuard, freqB.getNextValue() * (kB0 + t * (kB1 - kB0)));
            const auto dtA = fa / currentSampleRate, dtB = fb / currentSampleRate;

            va[i] = static_cast<float> (voiceSample (0, shapeA, phaseA, dtA, sawA) * levelA * 0.5 * g);
            vb[i] = static_cast<float> (voiceSample (1, shapeB, phaseB, dtB, sawB) * levelB * 0.5 * g);

            phaseA += dtA;
            phaseB += dtB;
            phaseA -= std::floor (phaseA);
            phaseB -= std::floor (phaseB);
        }

        if (airOn)
        {
            if (! airWasOn)
                airFilter.reset();      // fresh history: the filtered sound fades in over the filter length

            // Matched level: each voice's makeup gain is computed from the filter's known
            // response at that voice's partials (no measuring, so no lag and no overshoot).
            // Pitch moves between the block's start and target frequency; makeup grows with
            // pitch, so the lower of the two is used: never louder than the dry voice.
            const auto fLowA = juce::jmin (fStartA, freqA.getCurrentValue(), freqA.getTargetValue()) * juce::jmin (kA0, kA1);
            const auto fLowB = juce::jmin (fStartB, freqB.getCurrentValue(), freqB.getTargetValue()) * juce::jmin (kB0, kB1);
            const auto sr = currentSampleRate;

            airFilter.process (va, vb, n, [&] (double sigmaSamples, int channel)
            {
                if (physical)
                    return physicalGain;
                const auto k = atmosphere::kForSigmaSamples (sigmaSamples, sr);
                const auto& shape = channel == 0 ? shapeA : shapeB;
                const auto fLow   = channel == 0 ? fLowA : fLowB;
                const bool saw    = channel == 0 ? sawA : sawB;
                return static_cast<float> (shape.isSpectrum
                    ? atmosphere::matchedMakeupPartials (k, fLow, shape.ratios.data(), shape.amps.data(), shape.count)
                    : atmosphere::matchedMakeup (k, fLow, saw, sr));
            });
        }

        airWasOn = airOn;

        // Last line of protection for ears and speakers: never send more than +/-1.0.
        float blockPeak = 0.0f;
        auto safe = [&blockPeak] (float v)
        {
            const auto a = std::abs (v);
            if (! (a <= 1.0f))   // also catches NaN
            {
                blockPeak = std::isfinite (a) ? juce::jmax (blockPeak, a) : 1.0e9f;
                return std::isfinite (v) ? juce::jlimit (-1.0f, 1.0f, v) : 0.0f;
            }
            blockPeak = juce::jmax (blockPeak, a);
            return v;
        };

        if (numCh >= 2)
        {
            auto* left  = buffer.getWritePointer (0, start);
            auto* right = buffer.getWritePointer (1, start);
            for (int i = 0; i < n; ++i)
            {
                left[i]  = safe (gainAL * va[i] + gainBL * vb[i]);
                right[i] = safe (gainAR * va[i] + gainBR * vb[i]);
            }
            for (int ch = 2; ch < numCh; ++ch)
                buffer.clear (ch, start, n);
        }
        else if (numCh == 1)
        {
            auto* out = buffer.getWritePointer (0, start);
            for (int i = 0; i < n; ++i)
                out[i] = safe (va[i] + vb[i]);
        }

        if (blockPeak > 1.0f)
            ++clipCount;
        if (blockPeak > peakBeforeClip.load())
            peakBeforeClip = blockPeak;
    }
}

juce::AudioProcessorEditor* EclipticAudioProcessor::createEditor()
{
    return new EclipticAudioProcessorEditor (*this);
}

void EclipticAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void EclipticAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EclipticAudioProcessor();
}
