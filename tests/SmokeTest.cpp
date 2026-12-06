// Headless smoke test: runs the real processor, checks the tones and the
// atmosphere stage it renders, prints the mapping readout, and (optionally)
// writes the listening-test renders, all normalised to the same RMS level.
//
// Usage: EclipticSmokeTest [output-directory]

#include "PluginProcessor.h"
#include "Parameters.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlock = 512;
    int failures = 0;

    // Program indices (see EclipticAudioProcessor::presets()).
    constexpr int kTest1Drone = 0, kTest2Playable = 1, kTest2bHold = 2, kTest3PlutoAir = 3, kLock = 4, kPlayablePN = 5, kMarsAir = 6;
    constexpr int kMoonsPluto = 7, kMoonsPlutoLock = 8, kMoonsPlutoOverNeptune = 9, kMoonsJupiter = 10, kMoonsUranus = 11, kMoonsSaturn = 12;
    constexpr int kKeplerEris = 13, kKeplerPlutoNeptune = 14, kKeplerPlutoMoons = 15;

    // Instantaneous frequency of voice A along a render, from zero crossings of the left channel
    // (voice A dominates it at the default spread). Returns {min, max} over the steady part.
    std::pair<double, double> pitchRange (const juce::AudioBuffer<float>& stereo, double fromSec, double toSec)
    {
        const auto* x = stereo.getReadPointer (0);
        const auto from = static_cast<int> (fromSec * kSampleRate);
        const auto to = juce::jmin (stereo.getNumSamples(), static_cast<int> (toSec * kSampleRate));
        double lo = 1.0e9, hi = 0.0;
        int lastCross = -1, crossings = 0, windowStart = from;
        for (int i = from + 1; i < to; ++i)
        {
            if (x[i - 1] <= 0.0f && x[i] > 0.0f)
            {
                if (lastCross >= 0) ++crossings;
                lastCross = i;
            }
            if (i - windowStart >= static_cast<int> (0.1 * kSampleRate))
            {
                if (crossings > 2)
                {
                    const auto f = crossings / ((i - windowStart) / kSampleRate);
                    lo = std::min (lo, f);
                    hi = std::max (hi, f);
                }
                windowStart = i;
                crossings = 0;
            }
        }
        return { lo, hi };
    }

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << "\n";
        if (! ok)
        {
            ++failures;
            if (std::getenv ("GITHUB_ACTIONS") != nullptr)   // visible on the run page without opening the log
                std::cout << "::error title=" << "Smoke test" << "::" << what << "\n";
        }
    }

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

    double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
    {
        double acc = 0.0;
        for (int i = from; i < to; ++i)
            acc += static_cast<double> (b.getSample (0, i)) * b.getSample (0, i);
        return 10.0 * std::log10 (acc / juce::jmax (1, to - from) + 1e-30);
    }

    void setPlain (EclipticAudioProcessor& p, const char* id, float v)
    {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    void usePreset (EclipticAudioProcessor& p, int index)
    {
        p.setCurrentProgram (index);
        p.rebuildAirFilterNow();   // no message loop runs here, so build the air filter directly
    }

    struct Note { int key; double seconds; };

    // Plays notes back to back (legato off: each note is released before the next).
    juce::AudioBuffer<float> render (EclipticAudioProcessor& p, const std::vector<Note>& notes, double tailSeconds = 0.3)
    {
        p.prepareToPlay (kSampleRate, kBlock);
        p.rebuildAirFilterNow();

        double totalSec = tailSeconds;
        for (const auto& n : notes) totalSec += n.seconds;

        const auto total = static_cast<int> (totalSec * kSampleRate);
        juce::AudioBuffer<float> out (2, total);
        juce::AudioBuffer<float> block (2, kBlock);

        // Absolute sample positions of note events.
        std::vector<std::pair<int, juce::MidiMessage>> events;
        int pos = 0;
        for (const auto& n : notes)
        {
            events.emplace_back (pos, juce::MidiMessage::noteOn (1, n.key, 0.8f));
            pos += static_cast<int> (n.seconds * kSampleRate);
            events.emplace_back (pos - 1, juce::MidiMessage::noteOff (1, n.key));
        }

        for (int start = 0; start < total; start += kBlock)
        {
            const auto len = juce::jmin (kBlock, total - start);
            juce::MidiBuffer midi;
            for (const auto& [at, msg] : events)
                if (at >= start && at < start + len)
                    midi.addEvent (msg, at - start);

            block.setSize (2, len, false, false, true);
            block.clear();
            p.processBlock (block, midi);
            out.copyFrom (0, start, block, 0, 0, len);
            out.copyFrom (1, start, block, 1, 0, len);
        }

        return out;
    }

    // Mono mixdown (L + R) / 2 for analysis; renders stay stereo for listening.
    juce::AudioBuffer<float> mixdown (const juce::AudioBuffer<float>& stereo)
    {
        juce::AudioBuffer<float> m (1, stereo.getNumSamples());
        m.clear();
        m.addFrom (0, 0, stereo, 0, 0, stereo.getNumSamples(), 0.5f);
        m.addFrom (0, 0, stereo, 1, 0, stereo.getNumSamples(), 0.5f);
        return m;
    }

    juce::AudioBuffer<float> holdStereo (EclipticAudioProcessor& p, int key, double seconds) { return render (p, { { key, seconds } }); }
    juce::AudioBuffer<float> hold (EclipticAudioProcessor& p, int key, double seconds) { return mixdown (holdStereo (p, key, seconds)); }

    void expectTones (EclipticAudioProcessor& p, int note, const juce::String& label)
    {
        const auto tones = p.computeTones (note - 60);
        auto audio = hold (p, note, 1.0);
        const auto skip = static_cast<int> (0.2 * kSampleRate);
        const auto* x = audio.getReadPointer (0, skip);
        const auto n = static_cast<int> (0.8 * kSampleRate);

        const auto eA = toneEnergy (x, n, tones.hzA), eB = toneEnergy (x, n, tones.hzB);
        const auto eOff = toneEnergy (x, n, tones.hzA * 1.25);
        check (eA > 100.0 * eOff && eB > 100.0 * eOff,
               label + ": energy at A " + juce::String (tones.hzA, 2) + " Hz and B " + juce::String (tones.hzB, 2) + " Hz");
    }

    // dB of the 2nd harmonic of voice A relative to its fundamental (saw waves).
    double secondHarmonicDb (EclipticAudioProcessor& p)
    {
        const auto tones = p.computeTones (0.0);
        auto audio = hold (p, 60, 1.5);
        const auto skip = static_cast<int> (0.5 * kSampleRate);
        const auto* x = audio.getReadPointer (0, skip);
        const auto n = static_cast<int> (1.0 * kSampleRate);
        return 10.0 * std::log10 (toneEnergy (x, n, 2.0 * tones.hzA) / toneEnergy (x, n, tones.hzA));
    }

    double steadyRmsDb (EclipticAudioProcessor& p)
    {
        auto audio = hold (p, 60, 2.0);
        return rmsDb (audio, static_cast<int> (1.0 * kSampleRate), static_cast<int> (2.0 * kSampleRate));
    }

    void writeWav (const juce::File& file, juce::AudioBuffer<float> audio, double targetRmsDb = -20.0)
    {
        // Normalise to a common RMS (of the mono mixdown) so the renders compare at matched loudness.
        const auto current = rmsDb (mixdown (audio), 0, audio.getNumSamples());
        audio.applyGain (juce::Decibels::decibelsToGain (static_cast<float> (targetRmsDb - current)));
        const auto peak = audio.getMagnitude (0, audio.getNumSamples());   // all channels
        if (peak > 0.98f)
            audio.applyGain (0.98f / peak);   // rare: keep it from clipping

        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto options = juce::AudioFormatWriterOptions {}.withSampleRate (kSampleRate).withNumChannels (2).withBitsPerSample (16);

        if (auto writer = wav.createWriterFor (stream, options))
        {
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
            std::cout << "  wrote " << file.getFileName() << "\n";
        }
        else
        {
            check (false, "could not write " + file.getFileName());
        }
    }

    juce::AudioBuffer<float> concat (std::initializer_list<const juce::AudioBuffer<float>*> parts, double gapSeconds)
    {
        const auto gap = static_cast<int> (gapSeconds * kSampleRate);
        int total = 0;
        for (auto* b : parts) total += b->getNumSamples() + gap;

        juce::AudioBuffer<float> out (2, total);
        out.clear();
        int pos = 0;
        for (auto* b : parts)
        {
            out.copyFrom (0, pos, *b, 0, 0, b->getNumSamples());
            out.copyFrom (1, pos, *b, 1, 0, b->getNumSamples());
            pos += b->getNumSamples() + gap;
        }
        return out;
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = dynamic_cast<EclipticAudioProcessor&> (*base);
    p.setPlayConfigDetails (0, 2, kSampleRate, kBlock);
    p.prepareToPlay (kSampleRate, kBlock);

    std::cout << "Ecliptic smoke test\n\n-- Pitch --\n";

    usePreset (p, kTest1Drone);
    const auto raw = p.computeTones (0.0);
    check (std::abs (raw.hzB / raw.hzA - 247.94 / 164.8) < 1e-9, "raw ratio: B/A equals measured Pluto:Neptune ratio");
    expectTones (p, 60, "raw ratio, C4");

    usePreset (p, kLock);
    const auto locked = p.computeTones (0.0);
    check (locked.locked && std::abs (locked.hzB / locked.hzA - 1.5) < 1e-9, "3:2 lock: B/A is exactly 1.5");
    check (std::abs (locked.hzA - raw.hzA) < 1e-9, "3:2 lock: A stays on the measured tone");
    expectTones (p, 72, "3:2 lock, C5 (key transpose)");

    usePreset (p, kPlayablePN);
    const auto playable = p.computeTones (0.0);
    check (std::abs (playable.hzA / playable.hzB - std::exp2 (5.0 / 12.0)) < 1e-9, "playable: Pluto:Neptune folds to a quantized fourth");

    std::cout << "\n-- Hold mode and stereo --\n";

    usePreset (p, kTest2bHold);
    {
        const auto at0 = p.computeTones (0.0), up = p.computeTones (7.0);
        check (std::abs (up.hzB - at0.hzB) < 1e-9 && std::abs (up.hzA / at0.hzA - std::exp2 (7.0 / 12.0)) < 1e-9,
               "B holds: keys move A by a fifth, B stays on " + juce::String (at0.hzB, 2) + " Hz");

        auto st = holdStereo (p, 67, 1.0);
        const auto skip = static_cast<int> (0.2 * kSampleRate);
        const auto n = static_cast<int> (0.8 * kSampleRate);
        const auto aL = toneEnergy (st.getReadPointer (0, skip), n, up.hzA), aR = toneEnergy (st.getReadPointer (1, skip), n, up.hzA);
        const auto bL = toneEnergy (st.getReadPointer (0, skip), n, up.hzB), bR = toneEnergy (st.getReadPointer (1, skip), n, up.hzB);
        const auto aSide = 10.0 * std::log10 (aL / aR), bSide = 10.0 * std::log10 (bR / bL);
        check (aSide > 6.0 && bSide > 6.0, "spread 0.6: A sits " + juce::String (aSide, 1) + " dB left, B " + juce::String (bSide, 1) + " dB right");
    }

    std::cout << "\n-- Moon systems --\n";

    usePreset (p, kMoonsPluto);
    {
        const auto shape = p.computeVoiceShape (0, 0.0);
        check (shape.isSpectrum && shape.count == 5, "Pluto system: 5 partials (Hydra, Kerberos, Nix, Styx, Charon)");
        check (std::abs (shape.ratios[4] / (38.20 / 6.387222) - 1.0) < 1e-6, "Pluto system: Charon / Hydra = " + juce::String (shape.ratios[4], 3) + " (measured periods)");

        auto audio = hold (p, 60, 1.5);
        const auto skip = static_cast<int> (0.4 * kSampleRate);
        const auto* x = audio.getReadPointer (0, skip);
        const auto n = static_cast<int> (1.0 * kSampleRate);
        bool allPresent = true;
        for (int i = 0; i < shape.count; ++i)
        {
            const auto f = shape.fundamentalHz * shape.ratios[static_cast<size_t> (i)];
            allPresent = allPresent && toneEnergy (x, n, f) > 30.0 * toneEnergy (x, n, f * 1.06);
        }
        check (allPresent, "Pluto system: every partial sounds at its predicted frequency");
        std::cout << "\n" << p.describeMapping() << "\n\n";
    }

    usePreset (p, kMoonsPlutoLock);
    {
        const auto shape = p.computeVoiceShape (0, 0.0);
        check (std::abs (shape.ratios[3] - 2.0) < 1e-9 && std::abs (shape.ratios[1] - 1.2) < 1e-9 && std::abs (shape.ratios[2] - 1.5) < 1e-9,
               "Pluto system, resonance lock: Kerberos 6:5, Nix 3:2, Styx 2:1 above Hydra");
        const auto up = p.computeVoiceShape (0, 7.0);
        check (std::abs (up.fundamentalHz / shape.fundamentalHz - std::exp2 (7.0 / 12.0)) < 1e-9, "Moon system follows key transpose");
    }

    usePreset (p, kMoonsPluto);
    {
        const auto dryRms = steadyRmsDb (p);
        setPlain (p, ecliptic::param::atmosphereOn, 1.0f);
        setPlain (p, ecliptic::param::airOf, 3.0f);   // Pluto (Earth, Mars, Titan, Pluto)
        p.rebuildAirFilterNow();
        const auto wetRms = steadyRmsDb (p);
        check (std::abs (wetRms - dryRms) < 1.0, "Pluto system in Pluto air, matched level: " + juce::String (wetRms - dryRms, 2) + " dB");
        setPlain (p, ecliptic::param::atmosphereOn, 0.0f);
    }

    std::cout << "\n-- Kepler --\n";

    usePreset (p, kKeplerEris);
    {
        // Eris (e = 0.438) at full depth: pitch swings by the perihelion/aphelion speed ratio,
        // (1 + e) / (1 - e) = 2.56, about 16 semitones end to end. Sine wave, A only audible.
        setPlain (p, ecliptic::param::waveformA, 0.0f);
        auto audio = holdStereo (p, 60, 6.5);          // a little more than one 6 s orbit
        const auto [lo, hi] = pitchRange (audio, 0.2, 6.4);   // only while the note is held
        const auto swing = 12.0 * std::log2 (hi / lo);
        check (swing > 14.5 && swing < 17.0, "Eris Kepler swing " + juce::String (swing, 1) + " semitones (model 16.3 incl. zero-crossing resolution)");
        std::cout << "\n" << p.describeMapping().fromFirstOccurrenceOf ("KEPLER", true, false).upToFirstOccurrenceOf ("ATMOSPHERE", false, false) << "\n";
    }

    usePreset (p, kKeplerPlutoNeptune);
    {
        check (std::abs (p.computeVoiceShape (1, 0.0).fundamentalHz) > 0.0, "Pluto swoops, Neptune steady: preset loads");
    }

    std::cout << "\n-- Atmosphere --\n";

    usePreset (p, kTest2Playable);
    const auto h2Dry = secondHarmonicDb (p);
    const auto rmsDry = steadyRmsDb (p);

    usePreset (p, kTest3PlutoAir);
    const auto h2Pluto = secondHarmonicDb (p);
    const auto rmsPluto = steadyRmsDb (p);
    std::cout << "\n" << p.describeMapping() << "\n\n";

    // Model at 10 m in Pluto air: loss 4.3 dB at 293.7 Hz, 17.0 dB at 587.3 Hz, so the
    // 2nd harmonic should fall by about 12.8 dB relative to the fundamental.
    check (h2Pluto - h2Dry < -11.0 && h2Pluto - h2Dry > -15.0,
           "Pluto air 10 m: 2nd harmonic vs fundamental changes by " + juce::String (h2Pluto - h2Dry, 1) + " dB (model: -12.8)");
    check (std::abs (rmsPluto - rmsDry) < 1.0,
           "matched level: on/off loudness differs by " + juce::String (rmsPluto - rmsDry, 2) + " dB");

    setPlain (p, ecliptic::param::levelMode, 1.0f);
    const auto rmsPhysical = steadyRmsDb (p);
    check (rmsPhysical - rmsDry < -60.0 && rmsPhysical - rmsDry > -100.0, "physical level (floor -80 dB): Pluto air is " + juce::String (rmsPhysical - rmsDry, 1) + " dB vs dry");
    setPlain (p, ecliptic::param::levelMode, 0.0f);

    usePreset (p, kMarsAir);
    {
        // 8th harmonic of voice A: model loss at 50 m in Mars air is about 4.4 dB more than at the fundamental.
        const auto tones = p.computeTones (0.0);
        auto wetAudio = hold (p, 60, 1.5);
        setPlain (p, ecliptic::param::atmosphereOn, 0.0f);
        auto dryAudio = hold (p, 60, 1.5);
        const auto skip = static_cast<int> (0.5 * kSampleRate);
        const auto n = static_cast<int> (1.0 * kSampleRate);
        auto ratio = [&] (const juce::AudioBuffer<float>& b)
        {
            const auto* x = b.getReadPointer (0, skip);
            return 10.0 * std::log10 (toneEnergy (x, n, 8.0 * tones.hzA) / toneEnergy (x, n, tones.hzA));
        };
        const auto change = ratio (wetAudio) - ratio (dryAudio);
        check (change < -3.0 && change > -6.0, "Mars air 50 m: 8th harmonic vs fundamental changes by " + juce::String (change, 1) + " dB (model: -4.4)");
    }

    // Listening-test renders, all at the same RMS.
    if (argc > 1)
    {
        std::cout << "\n-- Renders --\n";
        const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        dir.createDirectory();

        const std::vector<Note> phrase { { 60, 0.45 }, { 62, 0.45 }, { 64, 0.45 }, { 67, 0.9 },
                                         { 65, 0.45 }, { 64, 0.45 }, { 62, 0.45 }, { 60, 1.2 } };

        usePreset (p, kTest1Drone);
        auto drone = holdStereo (p, 60, 6.0);
        writeWav (dir.getChildFile ("test1-pluto-neptune-drone.wav"), drone);

        usePreset (p, kTest1Drone);
        auto rawPart = holdStereo (p, 60, 4.0);
        usePreset (p, kLock);
        auto lockPart = holdStereo (p, 60, 4.0);
        writeWav (dir.getChildFile ("test1b-pluto-neptune-raw-then-lock.wav"), concat ({ &rawPart, &lockPart }, 0.0));

        usePreset (p, kTest2Playable);
        auto dryPhrase = render (p, phrase);
        writeWav (dir.getChildFile ("test2-haumea-eris-phrase.wav"), dryPhrase);

        usePreset (p, kTest2bHold);
        auto holdPhrase = render (p, phrase);
        writeWav (dir.getChildFile ("test2b-haumea-plays-eris-holds.wav"), holdPhrase);

        usePreset (p, kTest3PlutoAir);
        auto plutoPhrase = render (p, phrase);
        writeWav (dir.getChildFile ("test3-haumea-eris-pluto-air-AB.wav"), concat ({ &dryPhrase, &plutoPhrase }, 0.6));

        usePreset (p, kMarsAir);
        auto marsPhrase = render (p, phrase);
        writeWav (dir.getChildFile ("test3b-haumea-eris-mars-air-AB.wav"), concat ({ &dryPhrase, &marsPhrase }, 0.6));

        usePreset (p, kMoonsPluto);
        auto plutoMeasured = holdStereo (p, 60, 4.0);
        usePreset (p, kMoonsPlutoLock);
        auto plutoLocked = holdStereo (p, 60, 4.0);
        writeWav (dir.getChildFile ("moons1-pluto-measured-then-lock.wav"), concat ({ &plutoMeasured, &plutoLocked }, 0.4));

        usePreset (p, kMoonsPlutoOverNeptune);
        auto chordPhrase = render (p, phrase);
        writeWav (dir.getChildFile ("moons2-pluto-chord-over-neptune-drone.wav"), chordPhrase);

        usePreset (p, kMoonsJupiter);
        auto jupiter = holdStereo (p, 60, 3.0);
        usePreset (p, kMoonsUranus);
        auto uranus = holdStereo (p, 60, 3.0);
        usePreset (p, kMoonsSaturn);
        auto saturn = holdStereo (p, 60, 3.0);
        writeWav (dir.getChildFile ("moons3-jupiter-uranus-saturn.wav"), concat ({ &jupiter, &uranus, &saturn }, 0.4));

        usePreset (p, kKeplerEris);
        auto eris = holdStereo (p, 60, 12.5);
        writeWav (dir.getChildFile ("kepler1-eris-two-orbits.wav"), eris);

        usePreset (p, kKeplerPlutoNeptune);
        auto pn = holdStereo (p, 60, 16.5);
        writeWav (dir.getChildFile ("kepler2-pluto-swoops-neptune-steady.wav"), pn);

        usePreset (p, kKeplerPlutoMoons);
        auto pm = render (p, { { 60, 5.0 }, { 55, 5.0 }, { 57, 5.0 }, { 53, 5.0 } });
        writeWav (dir.getChildFile ("kepler3-pluto-moon-chord-on-its-orbit.wav"), pm);
    }

    p.releaseResources();
    std::cout << (failures == 0 ? "\nALL SMOKE CHECKS PASSED\n" : "\nSMOKE CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
