#pragma once

#include "BodyDatabase.h"
#include "FirFilter.h"
#include "Kepler.h"
#include "Oscillator.h"
#include "SystemSpectrum.h"
#include "PitchMath.h"

#include <juce_audio_processors/juce_audio_processors.h>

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
    void releaseResources() override;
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

    // What one voice plays this block: a single tone, or a moon system's partials
    // (fundamental = the slowest moon; ratios relative to it).
    struct VoiceShape
    {
        bool isSpectrum { false };
        double fundamentalHz { 0.0 };
        int count { 0 };
        std::array<double, ecliptic::spectrum::kMaxPartials> ratios {};
        std::array<double, ecliptic::spectrum::kMaxPartials> amps {};
        ecliptic::spectrum::Output detail {};
    };

    // voice 0 = A, 1 = B. transposeSemitones is the key transpose (before hold mode).
    VoiceShape computeVoiceShape (int voice, double transposeSemitones) const;

    // Human-readable account of how the current tones are derived: which periods,
    // which octave scaling, what is measured and what is a design choice.
    juce::String describeMapping() const;

    // Rebuilds the atmosphere filter if the air, distance or sample rate changed.
    // Message thread only (the timer calls it). Lock-free towards the audio thread:
    // new coefficients are handed over and crossfaded in on the next block.
    void updateAirFilter();

    // Largest absolute sample produced before the output safety clip since the last call
    // (resets it). The clip limits output to +/-1.0 as a last line of protection.
    float takePeakBeforeSafetyClip() noexcept { return peakBeforeClip.exchange (0.0f); }
    int safetyClipCount() const noexcept { return clipCount.load(); }

    // Offline use (tests, rendering), where no message loop runs the timer: builds the
    // filter now and swaps it in at once. Not for use while a host is processing.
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
        int sourceA = 0;     // 0 single tone, 1 moon system
        int sourceB = 0;
        int moonWeights = 0; // 0 equal, 1 by size
        float levelA = 0.5f;
        float levelB = 0.5f;
        float keplerDepth = 0.0f;
        float keplerTime = 8.0f;
    };

    static ecliptic::BodyDatabase loadEmbeddedDatabase();
    static const std::vector<Preset>& presets();
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void timerCallback() override { updateAirFilter(); }

    const ecliptic::Body* bodyFor (const char* paramId) const;
    double keplerFactor (int voice, double phase) const;   // pitch multiplier from orbital speed
    const ecliptic::Body* airBody() const;
    bool atmosphereActive() const;
    std::optional<double> currentLockRatio() const;
    void setParam (const char* id, float plainValue);

    ecliptic::BodyDatabase database;
    juce::AudioProcessorValueTreeState state;
    std::vector<const ecliptic::Body*> airBodies;   // bodies with air data, in "Air of" order (no allocation on the audio thread)
    std::vector<ecliptic::spectrum::Input> systemInputs;          // per body index: its moons, ready for spectrum::compute
    std::vector<std::vector<const ecliptic::Body*>> systemMoons;  // per body index: the moons, for the readout
    int currentProgram { 0 };

    double currentSampleRate { 44100.0 };
    double phaseA { 0.0 }, phaseB { 0.0 };
    std::array<std::array<double, ecliptic::spectrum::kMaxPartials>, 2> partialPhases {};
    double keplerPhase { 0.0 };                  // orbit phase, 0 = perihelion (audio thread)
    std::atomic<double> keplerPhaseShown { 0.0 };  // copy for the readout
    std::vector<int> heldNotes;
    std::atomic<double> transposeSemis { 0.0 };
    juce::SmoothedValue<float> gate;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> freqA { 220.0 }, freqB { 330.0 };

    // Atmosphere stage
    ecliptic::dsp::SwappableFir airFilter;
    juce::AudioBuffer<float> voices;        // channel 0 = voice A, channel 1 = voice B (before panning)
    int maxBlock { 512 };
    std::atomic<double> preparedSampleRate { 0.0 };
    std::atomic<int> irTaps { 1 };
    juce::String irSignature;               // message thread only
    std::atomic<bool> airFilterDirty { true };   // set by prepareToPlay to force a rebuild
    bool airWasOn { false };
    std::atomic<float> peakBeforeClip { 0.0f };
    std::atomic<int> clipCount { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EclipticAudioProcessor)
};
