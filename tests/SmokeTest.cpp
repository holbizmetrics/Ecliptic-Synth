// Headless smoke test: runs the real processor, checks the tones it renders,
// prints the mapping readout, and writes a demo WAV:
//   4 s Pluto:Neptune raw ratio (measured, ~5 cents wide fifth)
//   4 s Pluto:Neptune 3:2 lock (pure fifth)
// Usage: EclipticSmokeTest [output.wav]

#include "PluginProcessor.h"
#include "Parameters.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <iostream>

namespace
{
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlock = 512;
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    // Goertzel power of one frequency in a mono signal.
    double toneEnergy (const float* x, int n, double hz)
    {
        const auto w = 2.0 * juce::MathConstants<double>::pi * hz / kSampleRate;
        const auto c = 2.0 * std::cos (w);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto s0 = x[i] + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        return (s1 * s1 + s2 * s2 - c * s1 * s2) / (static_cast<double> (n) * n);
    }

    void setPlain (EclipticAudioProcessor& p, const char* id, float v)
    {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    // Renders seconds of audio with one held note; appends to out if given.
    juce::AudioBuffer<float> render (EclipticAudioProcessor& p, int note, double seconds)
    {
        const auto total = static_cast<int> (seconds * kSampleRate);
        juce::AudioBuffer<float> result (1, total);
        juce::AudioBuffer<float> block (2, kBlock);

        for (int pos = 0; pos < total; pos += kBlock)
        {
            juce::MidiBuffer midi;
            if (pos == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);

            block.clear();
            p.processBlock (block, midi);
            result.copyFrom (0, pos, block, 0, 0, juce::jmin (kBlock, total - pos));
        }

        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        block.clear();
        p.processBlock (block, off);
        return result;
    }

    void expectTones (EclipticAudioProcessor& p, int note, const juce::String& label)
    {
        const auto tones = p.computeTones (note - 60);
        auto audio = render (p, note, 1.0);

        // Skip the 50 ms fade-in; analyse the steady part.
        const auto skip = static_cast<int> (0.1 * kSampleRate);
        const auto* x = audio.getReadPointer (0, skip);
        const auto n = audio.getNumSamples() - skip;

        const auto eA = toneEnergy (x, n, tones.hzA);
        const auto eB = toneEnergy (x, n, tones.hzB);
        const auto eOff = toneEnergy (x, n, tones.hzA * 1.25);

        check (eA > 100.0 * eOff && eB > 100.0 * eOff,
               label + ": energy at A " + juce::String (tones.hzA, 2) + " Hz and B " + juce::String (tones.hzB, 2) + " Hz");
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = dynamic_cast<EclipticAudioProcessor&> (*base);
    p.setPlayConfigDetails (0, 2, kSampleRate, kBlock);
    p.prepareToPlay (kSampleRate, kBlock);

    std::cout << "Ecliptic smoke test\n";

    // Raw ratio
    p.setCurrentProgram (0);
    auto raw = p.computeTones (0.0);
    check (std::abs (raw.hzB / raw.hzA - 247.94 / 164.8) < 1e-9, "raw ratio: B/A equals measured Pluto:Neptune ratio");
    expectTones (p, 60, "raw ratio, C4");
    std::cout << "\n" << p.describeMapping() << "\n\n";

    // Lock
    p.setCurrentProgram (1);
    auto locked = p.computeTones (0.0);
    check (locked.locked && std::abs (locked.hzB / locked.hzA - 1.5) < 1e-9, "3:2 lock: B/A is exactly 1.5");
    check (std::abs (locked.hzA - raw.hzA) < 1e-9, "3:2 lock: A stays on the measured tone");
    expectTones (p, 60, "3:2 lock, C4");
    std::cout << "\n" << p.describeMapping() << "\n\n";

    // Keyboard transpose
    const auto up = p.computeTones (12.0);
    check (std::abs (up.hzA - 2.0 * locked.hzA) < 1e-9, "key transpose: C5 doubles both voices");
    expectTones (p, 72, "3:2 lock, C5");

    // Playable
    p.setCurrentProgram (2);
    const auto playable = p.computeTones (0.0);
    check (playable.hzA > playable.hzB, "playable: per-voice shifts put Pluto above Neptune");
    check (std::abs (playable.hzA / playable.hzB - std::exp2 (5.0 / 12.0)) < 1e-9, "playable: interval is a quantized fourth");
    expectTones (p, 60, "playable, C4");
    std::cout << "\n" << p.describeMapping() << "\n\n";

    // Demo WAV: raw then lock, saw waves so the mistuned fifth's beating is audible.
    if (argc > 1)
    {
        setPlain (p, ecliptic::param::waveformA, 1.0f);
        setPlain (p, ecliptic::param::waveformB, 1.0f);

        p.setCurrentProgram (0);
        auto first = render (p, 60, 4.0);
        p.setCurrentProgram (1);
        auto second = render (p, 60, 4.0);

        juce::AudioBuffer<float> demo (1, first.getNumSamples() + second.getNumSamples());
        demo.copyFrom (0, 0, first, 0, 0, first.getNumSamples());
        demo.copyFrom (0, first.getNumSamples(), second, 0, 0, second.getNumSamples());
        demo.applyGain (0.8f / juce::jmax (0.001f, demo.getMagnitude (0, demo.getNumSamples())));

        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kSampleRate)
                                                       .withNumChannels (1)
                                                       .withBitsPerSample (16);
        if (auto writer = wav.createWriterFor (stream, options))
        {
            writer->writeFromAudioSampleBuffer (demo, 0, demo.getNumSamples());
            std::cout << "Wrote " << file.getFullPathName() << "\n";
        }
        else
        {
            check (false, "could not write demo WAV");
        }
    }

    p.releaseResources();
    std::cout << (failures == 0 ? "\nALL SMOKE CHECKS PASSED\n" : "\nSMOKE CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
