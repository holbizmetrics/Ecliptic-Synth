// Host-behaviour stress test. Exercises the processor the way DAWs do, including
// the unfriendly cases: processBlock before prepareToPlay, prepareToPlay with new
// rates and block sizes while the message thread rebuilds the atmosphere filter,
// blocks larger than announced, preset and parameter changes from the UI thread,
// state save/restore, and creating and destroying many instances.
//
// Build it with sanitizers to catch memory errors (ASan/UBSan) or data races (TSan).
// Usage: EclipticStressTest [seconds]

#include "PluginProcessor.h"
#include "Parameters.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <random>
#include <thread>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << "\n";
        if (! ok)
        {
            ++failures;
            if (std::getenv ("GITHUB_ACTIONS") != nullptr)   // visible on the run page without opening the log
                std::cout << "::error title=" << "Stress test" << "::" << what << "\n";
        }
    }

    std::atomic<int> nonFinite { 0 };
    std::atomic<float> worstPeak { 0.0f };

    bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const auto v = b.getSample (ch, i);
                if (! std::isfinite (v)) ++nonFinite;
                else if (std::abs (v) > worstPeak.load()) worstPeak = std::abs (v);
            }

        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)) || std::abs (b.getSample (ch, i)) > 4.0f)
                    return false;
        return true;
    }

    EclipticAudioProcessor& asEcliptic (juce::AudioProcessor& p) { return dynamic_cast<EclipticAudioProcessor&> (p); }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const double seconds = argc > 1 ? std::atof (argv[1]) : 4.0;
    std::cout << "Ecliptic stress test (" << seconds << " s)\n";

    // 1. Many instances, created and destroyed, some never prepared.
    for (int i = 0; i < 20; ++i)
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        if (i % 2 == 0)
        {
            p->setPlayConfigDetails (0, 2, 48000.0, 256);
            p->prepareToPlay (48000.0, 256);
        }
    }
    check (true, "20 instances created and destroyed");

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = asEcliptic (*base);
    p.setPlayConfigDetails (0, 2, 48000.0, 512);

    // 2. processBlock before prepareToPlay must be silent, not a crash.
    {
        juce::AudioBuffer<float> buf (2, 512);
        buf.clear();
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        p.processBlock (buf, midi);
        check (buf.getMagnitude (0, 512) <= 0.0f, "processBlock before prepareToPlay outputs silence");
    }

    // 3. Audio thread and message thread at once.
    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 }, prepares { 0 };
    std::atomic<float> overPeak { 0.0f }, maxPreClip { 0.0f };

    std::thread audio ([&]
    {
        std::mt19937 rng (1);
        const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0 };
        const int sizes[] = { 32, 64, 256, 512, 1024 };
        juce::AudioBuffer<float> buf (2, 4096);

        while (! stop)
        {
            const auto rate = rates[rng() % 4];
            const auto size = sizes[rng() % 5];
            p.prepareToPlay (rate, size);
            ++prepares;

            for (int b = 0; b < 150 && ! stop; ++b)
            {
                // Hosts sometimes send more samples than announced; also odd sizes.
                const int n = 1 + static_cast<int> (rng() % static_cast<unsigned> (size * 2));
                buf.setSize (2, n, false, false, true);
                buf.clear();

                juce::MidiBuffer midi;
                if (rng() % 4 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 48 + static_cast<int> (rng() % 36), 0.8f), static_cast<int> (rng() % static_cast<unsigned> (n)));
                if (rng() % 5 == 0) midi.addEvent (juce::MidiMessage::noteOff (1, 48 + static_cast<int> (rng() % 36)), 0);
                if (rng() % 97 == 0) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);

                p.processBlock (buf, midi);
                ++blocks;

                const auto pk = p.takePeakBeforeSafetyClip();
                if (pk > maxPreClip.load())
                    maxPreClip = pk;
                if (pk > 1.0f)
                {
                    static std::atomic<int> reported { 0 };
                    if (reported++ < 8)
                    {
                        juce::String desc;
                        for (auto* prm : p.getParameters())
                            if (auto* wp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                                desc << wp->getParameterID() << "=" << wp->getCurrentValueAsText() << " ";
                        std::cout << "  OVER " << pk << " rate " << rate << " block " << n << " | " << desc << "\n";
                    }
                    overPeak = juce::jmax (overPeak.load(), pk);
                }
                allFinite (buf);
            }

            if (rng() % 3 == 0)
                p.releaseResources();
        }
    });

    // The main thread plays the message thread: timer work, UI readout, presets, parameters, state.
    std::mt19937 rng (2);
    const char* ids[] = { ecliptic::param::atmosphereOn, ecliptic::param::airOf, ecliptic::param::distance,
                          ecliptic::param::keysPlay, ecliptic::param::levelMode, ecliptic::param::pitchMode,
                          ecliptic::param::bodyA, ecliptic::param::bodyB, ecliptic::param::periodSource,
                          ecliptic::param::stereoSpread, ecliptic::param::octaveOffset, ecliptic::param::inclination,
                          ecliptic::param::sourceA, ecliptic::param::sourceB, ecliptic::param::moonWeights,
                          ecliptic::param::keplerDepth, ecliptic::param::keplerTime, ecliptic::param::keplerTarget };
    int uiOps = 0;
    const auto until = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;

    while (juce::Time::getMillisecondCounterHiRes() < until)
    {
        p.updateAirFilter();
        juce::ignoreUnused (p.describeMapping());

        switch (rng() % 4)
        {
            case 0: p.setCurrentProgram (static_cast<int> (rng() % static_cast<unsigned> (p.getNumPrograms()))); break;
            case 1:
            {
                auto* param = p.getState().getParameter (ids[rng() % (sizeof (ids) / sizeof (ids[0]))]);
                param->setValueNotifyingHost (static_cast<float> (rng() % 1001) / 1000.0f);
                break;
            }
            case 2:
            {
                juce::MemoryBlock mb;
                p.getStateInformation (mb);
                p.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
                break;
            }
            default: break;
        }

        ++uiOps;
        std::this_thread::sleep_for (std::chrono::microseconds (200));
    }

    stop = true;
    audio.join();
    p.releaseResources();

    std::cout << "  " << blocks.load() << " blocks, " << prepares.load() << " prepares, " << uiOps << " UI operations\n";
    check (blocks > 1000 && prepares > 5, "audio and message threads ran concurrently");
    const auto preClip = juce::jmax (p.takePeakBeforeSafetyClip(), maxPreClip.load());
    if (std::getenv ("GITHUB_ACTIONS") != nullptr)
        std::cout << "::notice title=Stress test::" << blocks.load() << " blocks, " << prepares.load() << " prepares, "
                  << uiOps << " UI ops, output peak " << worstPeak.load() << ", peak before clip " << preClip << "\n";
    std::cout << "  output peak " << worstPeak.load() << ", peak before safety clip " << preClip
              << ", blocks that needed the clip " << p.safetyClipCount() << ", non-finite samples " << nonFinite.load() << "\n";
    check (nonFinite == 0 && worstPeak <= 1.0f, "output always finite and within +/-1.0");
    // Under random concurrent changes a block may very rarely brush full scale; the safety
    // clip catches that. It must stay rare and small.
    const auto clipShare = static_cast<double> (p.safetyClipCount()) / juce::jmax (1, blocks.load());
    check (preClip < 1.25f, "peak before the safety clip stays under 1.25 / +2 dB (" + juce::String (preClip, 3) + ")");
    check (clipShare < 1.0e-4, "safety clip touched in fewer than 1 in 10,000 blocks ("
                               + juce::String (p.safetyClipCount()) + " of " + juce::String (blocks.load()) + ")");

    std::cout << (failures == 0 ? "\nALL STRESS CHECKS PASSED\n" : "\nSTRESS CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
