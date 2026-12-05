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
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::keysPlay, 1 }, "Keys play",
                                                        StringArray { "Both voices (parallel)", "A only, B holds" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::stereoSpread, 1 }, "Stereo spread (A left, B right)",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.6f));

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

    lines.add (voiceLine ("A", *a, periodA, tones.octavesA, tones.shiftedA, tones.hzA, false));
    lines.add (voiceLine ("B", *b, periodB, tones.octavesB, tones.shiftedB, tones.hzB, true));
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

    const auto tones = computeTones (transposeSemis.load());
    freqA.setCurrentAndTargetValue (juce::jlimit (1.0, 20000.0, tones.hzA));
    freqB.setCurrentAndTargetValue (juce::jlimit (1.0, 20000.0, tones.hzB));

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

    const auto tones = computeTones (transposeSemis.load());
    freqA.setTargetValue (juce::jlimit (1.0, 20000.0, tones.hzA));
    freqB.setTargetValue (juce::jlimit (1.0, 20000.0, tones.hzB));

    const auto levelA = state.getRawParameterValue (param::levelA)->load();
    const auto levelB = state.getRawParameterValue (param::levelB)->load();
    const bool sawA   = state.getRawParameterValue (param::waveformA)->load() >= 0.5f;
    const bool sawB   = state.getRawParameterValue (param::waveformB)->load() >= 0.5f;
    const auto numCh  = buffer.getNumChannels();

    auto osc = [] (double phase, double dt, bool saw)
    {
        return saw ? osc::blepSaw (phase, dt) : osc::sine (phase);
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

        for (int i = 0; i < n; ++i)
        {
            const auto g  = static_cast<double> (gate.getNextValue());
            const auto fa = freqA.getNextValue(), fb = freqB.getNextValue();
            const auto dtA = fa / currentSampleRate, dtB = fb / currentSampleRate;

            va[i] = static_cast<float> (osc (phaseA, dtA, sawA) * levelA * 0.5 * g);
            vb[i] = static_cast<float> (osc (phaseB, dtB, sawB) * levelB * 0.5 * g);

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
            const auto fLowA = juce::jmin (fStartA, freqA.getCurrentValue(), freqA.getTargetValue());
            const auto fLowB = juce::jmin (fStartB, freqB.getCurrentValue(), freqB.getTargetValue());
            const auto sr = currentSampleRate;

            airFilter.process (va, vb, n, [&] (double sigmaSamples, int channel)
            {
                if (physical)
                    return physicalGain;
                const auto k = atmosphere::kForSigmaSamples (sigmaSamples, sr);
                return static_cast<float> (channel == 0 ? atmosphere::matchedMakeup (k, fLowA, sawA, sr)
                                                        : atmosphere::matchedMakeup (k, fLowB, sawB, sr));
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
