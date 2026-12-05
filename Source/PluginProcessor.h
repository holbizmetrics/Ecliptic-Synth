#pragma once

#include "BodyDatabase.h"
#include "Oscillator.h"
#include "PitchMath.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <vector>

// v1: two orbital oscillators (voices A and B) with three pitch modes and
// keyboard transpose, then an optional atmosphere stage (v0: classical sound
// absorption of a chosen world's air at a listener distance). The pair sounds
// while any MIDI key is held; with key transpose on, the last held key moves
// both voices (C4 = data pitch). See docs/ARCHITECTURE.md.
class EclipticAudioProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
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
    // In "A only, B holds" mode, B ignores the transpose and stays on its data pitch.
    ecliptic::pitch::PairTones computeTones (double transposeSemitones) const;

    // Human-readable account of how the current tones are derived: which periods,
    // which octave scaling, what is measured and what is a design choice.
    juce::String describeMapping() const;

    // Rebuilds the atmosphere filter now and makes it active for the next block.
    // For offline use (tests, rendering) where no message loop runs the timer.
    // Not for use while the host is calling processBlock().
    void rebuildAirFilterNow();

private:
    struct Preset
    {
        const char* name;
        const char* bodyA;
        const char* bodyB;
        int periodSource;   // 0 rotation, 1 orbit
        int pitchMode;      // ecliptic::pitch::PitchMode
        bool saw;           // both voices saw (true) or sine (false)
        const char* airOf;  // nullptr = atmosphere off
        float distanceM;
        bool bHolds = false; // keys move A only; B drones on its data pitch
    };

    static ecliptic::BodyDatabase loadEmbeddedDatabase();
    static const std::vector<Preset>& presets();
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void timerCallback() override;   // rebuilds the atmosphere filter off the audio thread

    const ecliptic::Body* bodyFor (const char* paramId) const;
    const ecliptic::Body* airBody() const;
    bool atmosphereActive() const;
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

    // Atmosphere stage
    juce::dsp::Convolution airFilter;
    juce::AudioBuffer<float> voices;        // channel 0 = voice A, channel 1 = voice B (before panning)
    int maxBlock { 512 };
    std::atomic<double> preparedSampleRate { 0.0 };
    std::atomic<int> irTaps { 1 };
    juce::String irSignature;               // message thread only
    double msDry { 0.0 }, msWet { 0.0 };    // smoothed mean squares for level matching
    juce::SmoothedValue<float> airGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EclipticAudioProcessor)
};
