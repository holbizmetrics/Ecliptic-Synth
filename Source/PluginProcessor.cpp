#include "PluginProcessor.h"

#include "Parameters.h"
#include "PitchMath.h"

#include <BinaryData.h>

using namespace ecliptic;

EclipticAudioProcessor::EclipticAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      database (loadEmbeddedDatabase()),
      state (*this, nullptr, "EclipticState", createParameterLayout())
{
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

juce::AudioProcessorValueTreeState::ParameterLayout EclipticAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto bodyNames = database.names();
    if (bodyNames.isEmpty())
        bodyNames.add ("None");

    const auto plutoIndex = jmax (0, bodyNames.indexOf ("Pluto"));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::bodyA, 1 }, "Body A", bodyNames, plutoIndex));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::periodSourceA, 1 }, "Period source A",
                                                        StringArray { "Rotation", "Orbit" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { param::autoOctave, 1 }, "Auto octave", true));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { param::octaveShiftA, 1 }, "Octave shift A", 0, 60, 27));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::quantize, 1 }, "Quantize",
                                                        StringArray { "Off (raw ratio)", "Chromatic" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { param::waveformA, 1 }, "Waveform A",
                                                        StringArray { "Sine", "Saw" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { param::inclination, 1 }, "Inclination detune", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::masterTune, 1 }, "Master tune (A4)",
                                                       NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { param::levelA, 1 }, "Level A",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    return layout;
}

double EclipticAudioProcessor::computeVoiceAFrequency() const
{
    const auto& bodies = database.bodies();
    if (bodies.empty())
        return 220.0;

    const auto bodyIndex = juce::jlimit (0, static_cast<int> (bodies.size()) - 1,
                                         static_cast<int> (state.getRawParameterValue (param::bodyA)->load()));
    const auto& body = bodies[static_cast<size_t> (bodyIndex)];

    const bool useOrbit = state.getRawParameterValue (param::periodSourceA)->load() >= 0.5f;
    const auto f = pitch::frequencyFromPeriod (useOrbit ? body.orbitPeriodS : body.rotationPeriodS);

    const bool autoOct = state.getRawParameterValue (param::autoOctave)->load() >= 0.5f;
    const auto octaves = autoOct ? pitch::autoOctaveShift (f)
                                 : static_cast<int> (state.getRawParameterValue (param::octaveShiftA)->load());

    auto hz = pitch::shiftOctaves (f, octaves);

    if (state.getRawParameterValue (param::quantize)->load() >= 0.5f)
        hz = pitch::quantizeChromatic (hz, state.getRawParameterValue (param::masterTune)->load());

    if (state.getRawParameterValue (param::inclination)->load() >= 0.5f && body.inclinationDeg.has_value())
        hz = pitch::applyCents (hz, pitch::inclinationDetuneCents (*body.inclinationDeg));

    // Keep the oscillator inside a sane range even with manual octave shifts.
    return juce::jlimit (1.0, 20000.0, hz);
}

void EclipticAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    gate.reset (sampleRate, 0.05);
    frequency.reset (sampleRate, 0.02);
    frequency.setCurrentAndTargetValue (computeVoiceAFrequency());
    phase = 0.0;
    heldNotes = 0;
}

bool EclipticAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void EclipticAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();

        if (msg.isNoteOn())
            ++heldNotes;
        else if (msg.isNoteOff())
            heldNotes = juce::jmax (0, heldNotes - 1);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            heldNotes = 0;
    }

    gate.setTargetValue (heldNotes > 0 ? 1.0f : 0.0f);
    frequency.setTargetValue (computeVoiceAFrequency());

    const auto level  = state.getRawParameterValue (param::levelA)->load();
    const bool saw    = state.getRawParameterValue (param::waveformA)->load() >= 0.5f;
    const auto numCh  = buffer.getNumChannels();

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const auto sample = saw ? static_cast<float> (2.0 * phase - 1.0)
                                : static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * phase));
        const auto out = sample * level * gate.getNextValue();

        for (int ch = 0; ch < numCh; ++ch)
            buffer.setSample (ch, i, out);

        phase += frequency.getNextValue() / currentSampleRate;
        phase -= std::floor (phase);
    }
}

juce::AudioProcessorEditor* EclipticAudioProcessor::createEditor()
{
    // Phase 1 uses the generic editor; the orbit-view UI comes in phase 6.
    return new juce::GenericAudioProcessorEditor (*this);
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
