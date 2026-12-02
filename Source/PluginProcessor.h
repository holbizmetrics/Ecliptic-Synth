#pragma once

#include "BodyDatabase.h"
#include "PitchMath.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

// v1: two orbital oscillators (voices A and B) with three pitch modes and
// keyboard transpose. The pair sounds while any MIDI key is held; with key
// transpose on, the last held key moves both voices (C4 = data pitch).
// The atmosphere stage comes next (see docs/ARCHITECTURE.md).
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
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    const ecliptic::BodyDatabase& getBodyDatabase() const noexcept { return database; }
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    // Current pair tones from parameters and data (transpose given in semitones).
    ecliptic::pitch::PairTones computeTones (double transposeSemitones) const;

    // Human-readable account of how the current tones are derived: which periods,
    // which octave scaling, what is measured and what is a design choice.
    juce::String describeMapping() const;

private:
    struct Preset
    {
        const char* name;
        const char* bodyA;
        const char* bodyB;
        int periodSource;   // 0 rotation, 1 orbit
        int pitchMode;      // ecliptic::pitch::PitchMode
    };

    static ecliptic::BodyDatabase loadEmbeddedDatabase();
    static const std::vector<Preset>& presets();
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    const ecliptic::Body* bodyFor (const char* paramId) const;
    std::optional<double> currentLockRatio() const;
    void setParam (const char* id, float plainValue);

    ecliptic::BodyDatabase database;
    juce::AudioProcessorValueTreeState state;
    int currentProgram { 0 };

    double currentSampleRate { 44100.0 };
    double phaseA { 0.0 }, phaseB { 0.0 };
    std::vector<int> heldNotes;
    std::atomic<double> transposeSemis { 0.0 };
    juce::SmoothedValue<float> gate;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> freqA { 220.0 }, freqB { 330.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EclipticAudioProcessor)
};
