#pragma once

// Two-channel FIR filter whose coefficients can be replaced from another thread
// without locks or allocation on the audio thread. No JUCE dependency.
//
// Threading contract:
//   - publish()        : one writer thread (the message thread). May allocate nothing; copies into a spare slot.
//   - process(), reset(): the audio thread only.
// The writer fills the slot the audio thread is not using and raises a flag. At the
// start of its next block the audio thread crossfades from the old coefficients to
// the new ones over that block, then hands the old slot back. While a swap is
// pending, publish() returns false and the writer simply tries again later.

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace ecliptic::dsp
{
    class SwappableFir
    {
    public:
        static constexpr int kMaxTaps = 1024;

        SwappableFir()
        {
            for (auto& s : slots) { s.taps.fill (0.0f); s.taps[0] = 1.0f; s.length = 1; }
            reset();
        }

        // Writer thread. Returns false if the previous update has not been taken yet.
        // 'tag' travels with the coefficients (Ecliptic uses the Gaussian k) and is handed
        // to the gain function in process().
        bool publish (const std::vector<float>& taps, double tag = 0.0) noexcept
        {
            if (swapPending.load (std::memory_order_acquire) || taps.empty())
                return false;

            const auto n = static_cast<int> (taps.size() < static_cast<size_t> (kMaxTaps) ? taps.size() : static_cast<size_t> (kMaxTaps));
            auto& back = slots[static_cast<size_t> (1 - front.load (std::memory_order_acquire))];
            back.taps.fill (0.0f);
            for (int i = 0; i < n; ++i)
                back.taps[static_cast<size_t> (i)] = taps[static_cast<size_t> (i)];
            back.length = n;
            back.tag = tag;

            swapPending.store (true, std::memory_order_release);
            return true;
        }

        bool hasPendingSwap() const noexcept { return swapPending.load (std::memory_order_acquire); }
        int length() const noexcept { return slots[static_cast<size_t> (front.load (std::memory_order_acquire))].length; }

        // Audio thread: clears the signal history.
        void reset() noexcept
        {
            for (auto& h : history) h.fill (0.0f);
            writePos = 0;
        }

        // Audio thread: filters channels 0 and 1 in place (n samples each), unity gain.
        void process (float* ch0, float* ch1, int n) noexcept
        {
            process (ch0, ch1, n, [] (double, int) { return 1.0f; });
        }

        // Audio thread: as above, with an output gain per coefficient set and channel:
        // gainFor (tag, channel) -> float. During a swap each set's output is scaled by
        // its own gain before the crossfade, so a gain meant for one filter is never
        // applied to the other's output.
        template <typename GainFn>
        void process (float* ch0, float* ch1, int n, GainFn&& gainFor) noexcept
        {
            const bool swapping = swapPending.load (std::memory_order_acquire);
            const auto oldIndex = front.load (std::memory_order_relaxed);
            const auto& oldC = slots[static_cast<size_t> (oldIndex)];
            const auto& newC = slots[static_cast<size_t> (1 - oldIndex)];
            float* chans[2] = { ch0, ch1 };
            const float gOld[2] = { gainFor (oldC.tag, 0), gainFor (oldC.tag, 1) };
            const float gNew[2] = { swapping ? gainFor (newC.tag, 0) : 0.0f, swapping ? gainFor (newC.tag, 1) : 0.0f };

            for (int i = 0; i < n; ++i)
            {
                // Doubled circular history: the last kMaxTaps samples are contiguous ending at writePos + kMaxTaps.
                for (int c = 0; c < 2; ++c)
                {
                    auto& h = history[static_cast<size_t> (c)];
                    h[static_cast<size_t> (writePos)] = chans[c][i];
                    h[static_cast<size_t> (writePos + kMaxTaps)] = chans[c][i];
                }

                const auto newest = writePos + kMaxTaps;   // index of x[n] in the doubled buffer
                const float mix = swapping ? static_cast<float> (i + 1) / static_cast<float> (n) : 0.0f;

                for (int c = 0; c < 2; ++c)
                {
                    const auto& h = history[static_cast<size_t> (c)];
                    auto y = gOld[c] * convolve (oldC, h, newest);
                    if (swapping)
                        y += mix * (gNew[c] * convolve (newC, h, newest) - y);
                    chans[c][i] = y;
                }

                writePos = (writePos + 1) % kMaxTaps;
            }

            if (swapping)
            {
                front.store (1 - oldIndex, std::memory_order_release);
                swapPending.store (false, std::memory_order_release);
            }
        }

    private:
        struct Coeffs
        {
            std::array<float, kMaxTaps> taps {};
            int length { 1 };
            double tag { 0.0 };
        };

        static float convolve (const Coeffs& c, const std::array<float, 2 * kMaxTaps>& h, int newest) noexcept
        {
            float acc = 0.0f;
            for (int k = 0; k < c.length; ++k)
                acc += c.taps[static_cast<size_t> (k)] * h[static_cast<size_t> (newest - k)];
            return acc;
        }

        std::array<Coeffs, 2> slots;
        std::atomic<int> front { 0 };
        std::atomic<bool> swapPending { false };
        std::array<std::array<float, 2 * kMaxTaps>, 2> history {};
        int writePos { 0 };
    };
} // namespace ecliptic::dsp
