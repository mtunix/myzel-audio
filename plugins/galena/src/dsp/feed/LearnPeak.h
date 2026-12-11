#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace galena::dsp
{

/**
    Learn's measurement (src/dsp/feed/NOTES.md, Learn): the raw input's sample peak, the louder
    channel, since the last reset. The audio thread measures every block; any other thread asks for a
    reset, which the audio thread carries out at its next block, and reads 0 until it has.
*/
class LearnPeak
{
public:
    /** Any thread: start again from 0 at the audio thread's next block. */
    void requestReset() noexcept { requests.fetch_add (1); }

    /** Any thread: the peak since the last reset was carried out, linear; 0 while one waits. */
    float peak() const noexcept
    {
        const auto asked = requests.load();
        return served.load() == asked ? value.load() : 0.0f;
    }

    /** Audio thread: n samples of one or two channels, before anything touches them. */
    void measure (const float* const* channels, int numChannels, int n) noexcept
    {
        if (const auto asked = requests.load(); asked != seen)
        {
            seen = asked;
            running = 0.0f;
        }

        // NaN fails every comparison, so it never counts; ±inf counts as the chain's largest input.
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                if (const auto a = std::abs (channels[c][i]); a > running)
                    running = std::min (a, limit);

        value.store (running);
        served.store (seen);
    }

    static constexpr float limit = 1000.0f;     // GalenaChain::maxInput

private:
    static_assert (std::atomic<float>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free);

    std::atomic<std::uint32_t> requests { 0 }, served { 0 };
    std::atomic<float> value { 0.0f };
    std::uint32_t seen = 0;     // the audio thread's own
    float running = 0.0f;
};

} // namespace galena::dsp
