#pragma once

#include "BodyDatabase.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Phase 1: one orbital oscillator (voice A) that drones the selected body's tone
// while any MIDI key is held. Later phases add voice B, wavetables, granular,
// the atmosphere stage and light-curve modulation (see docs/ARCHITECTURE.md).
class EclipticAudioProcessor final : public juce::AudioProcessor
{
public:
    EclipticAudioProcessor();
    ~EclipticAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    const ecliptic::BodyDatabase& getBodyDatabase() const noexcept { return database; }
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    // Current target frequency of voice A in Hz, derived from parameters and data.
    double computeVoiceAFrequency() const;

private:
    static ecliptic::BodyDatabase loadEmbeddedDatabase();
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    ecliptic::BodyDatabase database;
    juce::AudioProcessorValueTreeState state;

    double currentSampleRate { 44100.0 };
    double phase { 0.0 };
    int heldNotes { 0 };
    juce::SmoothedValue<float> gate;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> frequency { 220.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EclipticAudioProcessor)
};
