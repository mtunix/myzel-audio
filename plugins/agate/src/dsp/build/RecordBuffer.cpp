#include "dsp/build/RecordBuffer.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <thread>

namespace agate::build
{

namespace
{
    constexpr int stateMask = 7;
}

RecordBuffer::~RecordBuffer() = default;

RecordBuffer::State RecordBuffer::state() const noexcept
{
    return (State) (word.load (std::memory_order_acquire) & stateMask);
}

bool RecordBuffer::tryMove (State from, State to) noexcept
{
    // Spins only while process() holds the busy bit: microseconds, never a block's length.
    for (;;)
    {
        auto w = word.load (std::memory_order_acquire);
        if ((w & stateMask) != (int) from)
            return false;
        if ((w & busyBit) != 0)
        {
            std::this_thread::yield();
            continue;
        }
        if (word.compare_exchange_weak (w, (int) to, std::memory_order_acq_rel))
            return true;
    }
}

void RecordBuffer::prepare (double sampleRate)
{
    if (! juce::exactlyEqual (sampleRate, armedRate))
    {
        if (state() == State::recording)
        {
            finishedEnd.store (End::rateChanged, std::memory_order_release);
            word.store ((int) State::finished, std::memory_order_release);
        }
        else if (state() == State::waiting)
        {
            finishedEnd.store (End::rateChanged, std::memory_order_release);
            written.store (0, std::memory_order_release);
            word.store ((int) State::finished, std::memory_order_release);
        }
    }

    preparedRate = sampleRate;
}

bool RecordBuffer::arm (float seconds, bool onThreshold, float thresholdDb)
{
    if (state() != State::idle || preparedRate <= 0.0)
        return false;

    armedRate = preparedRate;
    capacityFrames = (std::int64_t) std::ceil ((double) std::clamp (seconds, minSeconds, maxSeconds) * armedRate);
    left.assign ((size_t) capacityFrames, 0.0f);
    right.assign ((size_t) capacityFrames, 0.0f);

    const auto preFrames = (size_t) std::max (1.0, std::ceil (preRollSeconds * armedRate));
    preLeft.assign (preFrames, 0.0f);
    preRight.assign (preFrames, 0.0f);
    preWritten = 0;

    waitForThreshold = onThreshold;
    threshold = std::pow (10.0f, std::clamp (thresholdDb, -90.0f, 0.0f) / 20.0f);
    written.store (0, std::memory_order_release);
    finishedEnd.store (End::none, std::memory_order_release);
    word.store ((int) (onThreshold ? State::waiting : State::recording), std::memory_order_release);
    return true;
}

void RecordBuffer::stop()
{
    // The audio thread may cross the threshold between two attempts: retry from whatever state it left.
    for (;;)
    {
        const auto s = state();
        if (s != State::recording && s != State::waiting)
            return;
        if (tryMove (s, State::finished))
        {
            finishedEnd.store (s == State::recording ? End::stopped : End::cancelled, std::memory_order_release);
            return;
        }
    }
}

void RecordBuffer::cancel()
{
    stop();
    if (state() == State::finished)
        release();
}

std::optional<RecordBuffer::Take> RecordBuffer::takeFinished()
{
    if (state() != State::finished)
        return std::nullopt;

    const auto frames = (size_t) written.load (std::memory_order_acquire);
    std::optional<Take> take;
    if (frames > 0)
    {
        take.emplace();
        left.resize (frames);
        right.resize (frames);
        take->left = std::move (left);
        take->right = std::move (right);
        take->rate = armedRate;
        take->end = finishedEnd.load (std::memory_order_acquire);
    }

    release();
    return take;
}

void RecordBuffer::release()
{
    left = {};
    right = {};
    preLeft = {};
    preRight = {};
    capacityFrames = 0;
    written.store (0, std::memory_order_release);
    word.store ((int) State::idle, std::memory_order_release);
}

void RecordBuffer::finishFromAudio (End e) noexcept
{
    finishedEnd.store (e, std::memory_order_release);
}

void RecordBuffer::process (const float* const* channels, int numChannels, int numFrames) noexcept
{
    const float* inL = channels != nullptr && numChannels > 0 ? channels[0] : nullptr;
    const float* inR = channels != nullptr && numChannels > 1 ? channels[1] : inL;

    const auto sampleAt = [] (const float* p, int i) noexcept { return p != nullptr ? p[i] : 0.0f; };

    if (inL != nullptr)
    {
        float block = 0.0f;
        for (int i = 0; i < numFrames; ++i)
            block = std::max (block, std::max (std::abs (inL[i]), std::abs (inR[i])));
        auto old = peak.load (std::memory_order_relaxed);
        while (block > old && ! peak.compare_exchange_weak (old, block, std::memory_order_relaxed)) {}
    }

    auto w = word.load (std::memory_order_acquire);
    for (;;)
    {
        const auto s = (State) (w & stateMask);
        if ((w & busyBit) != 0 || (s != State::waiting && s != State::recording))
            return;
        if (word.compare_exchange_weak (w, w | busyBit, std::memory_order_acq_rel))
            break;
    }

    auto s = (State) (w & stateMask);
    int i = 0;

    if (s == State::waiting)
    {
        const auto ring = (std::int64_t) preLeft.size();
        for (; i < numFrames; ++i)
        {
            const auto l = sampleAt (inL, i), r = sampleAt (inR, i);
            if (std::max (std::abs (l), std::abs (r)) >= threshold)
                break;

            const auto at = (size_t) (preWritten % ring);
            preLeft[at] = l;
            preRight[at] = r;
            ++preWritten;
        }

        if (i < numFrames)
        {
            const auto count = std::min ({ preWritten, ring, capacityFrames });
            for (std::int64_t k = 0; k < count; ++k)
            {
                const auto at = (size_t) ((preWritten - count + k) % ring);
                left[(size_t) k] = preLeft[at];
                right[(size_t) k] = preRight[at];
            }
            written.store (count, std::memory_order_release);
            s = State::recording;
        }
    }

    if (s == State::recording)
    {
        auto at = written.load (std::memory_order_relaxed);
        const auto room = (int) std::min<std::int64_t> (numFrames - i, capacityFrames - at);

        for (int k = 0; k < room; ++k, ++i)
        {
            left[(size_t) (at + k)] = sampleAt (inL, i);
            right[(size_t) (at + k)] = sampleAt (inR, i);
        }

        at += room;
        written.store (at, std::memory_order_release);

        if (at >= capacityFrames)
        {
            finishFromAudio (End::full);
            s = State::finished;
        }
    }

    word.store ((int) s, std::memory_order_release);
}

} // namespace agate::build
