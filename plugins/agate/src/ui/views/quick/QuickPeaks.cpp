#include "ui/views/quick/QuickPeaks.h"

#include "dsp/stream/FrameReader.h"

#include <algorithm>
#include <cmath>

namespace agate::ui
{

namespace
{
    constexpr int maxBuckets = 1 << 18;
    constexpr int chunkFrames = 1 << 16;

    /** Fills buckets as frames arrive in order, whatever the chunk size. */
    struct Accumulator
    {
        QuickPeaks::Summary& out;
        std::int64_t frame = 0;
        float lo = 0.0f, hi = 0.0f;
        double squares = 0.0;
        int count = 0;

        void add (const float* const* ch, int numChannels, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                auto a = ch[0][i];
                auto mn = a, mx = a;
                auto sq = (double) a * a;
                if (numChannels > 1)
                {
                    const auto b = ch[1][i];
                    mn = std::min (mn, b);
                    mx = std::max (mx, b);
                    sq = std::max (sq, (double) b * b);
                }
                if (count == 0)
                {
                    lo = mn;
                    hi = mx;
                }
                else
                {
                    lo = std::min (lo, mn);
                    hi = std::max (hi, mx);
                }
                squares += sq;
                if (++count == out.bucketFrames)
                    flush();
                ++frame;
            }
        }

        void flush()
        {
            if (count == 0)
                return;
            out.low.push_back (lo);
            out.high.push_back (hi);
            out.rms.push_back ((float) std::sqrt (squares / count));
            squares = 0.0;
            count = 0;
        }
    };
}

int QuickPeaks::bucketFor (std::int64_t frames) noexcept
{
    auto bucket = 16;
    while (frames / bucket > maxBuckets)
        bucket *= 2;
    return bucket;
}

void QuickPeaks::Summary::range (std::int64_t from, std::int64_t to, float& lowOut, float& highOut, float& rmsOut) const noexcept
{
    lowOut = highOut = rmsOut = 0.0f;
    if (high.empty() || to <= from)
        return;

    const auto count = (std::int64_t) high.size();
    auto b0 = juce::jlimit<std::int64_t> (0, count - 1, from / bucketFrames);
    auto b1 = juce::jlimit<std::int64_t> (b0 + 1, count, (to + bucketFrames - 1) / bucketFrames);

    auto lo = low[(size_t) b0], hi = high[(size_t) b0];
    auto squares = 0.0;
    for (auto b = b0; b < b1; ++b)
    {
        lo = std::min (lo, low[(size_t) b]);
        hi = std::max (hi, high[(size_t) b]);
        squares += (double) rms[(size_t) b] * rms[(size_t) b];
    }
    lowOut = lo;
    highOut = hi;
    rmsOut = (float) std::sqrt (squares / (double) (b1 - b0));
}

QuickPeaks::Summary QuickPeaks::summarise (const float* const* channels, int numChannels, std::int64_t frames, double rate)
{
    Summary s;
    s.frames = frames;
    s.rate = rate;
    s.bucketFrames = bucketFor (frames);
    s.low.reserve ((size_t) (frames / s.bucketFrames + 1));
    s.high.reserve (s.low.capacity());
    s.rms.reserve (s.low.capacity());
    Accumulator acc { s };
    acc.add (channels, std::min (2, numChannels), (int) frames);
    acc.flush();
    return s;
}

QuickPeaks::QuickPeaks() : juce::Thread ("Agate Quick peaks") {}

QuickPeaks::~QuickPeaks()
{
    signalThreadShouldExit();
    notify();
    stopThread (4000);
}

void QuickPeaks::request (const juce::String& key, const stream::SampleSource& source)
{
    const juce::ScopedLock sl (lock);
    if (key == wantedKey)
        return;

    wantedKey = key;
    wanted = source;
    ++generation;

    if (key.isEmpty())
    {
        hasWork = false;
        finished.reset();
        held.reset();
        return;
    }

    hasWork = true;
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
    notify();
}

bool QuickPeaks::poll()
{
    std::shared_ptr<Summary> next;
    {
        const juce::ScopedLock sl (lock);
        next = std::move (finished);
        if (next == nullptr && wantedKey.isEmpty() && held != nullptr)
        {
            held.reset();
            return true;
        }
    }
    if (next == nullptr)
        return false;
    held = std::move (next);
    return true;
}

bool QuickPeaks::reading() const
{
    const juce::ScopedLock sl (lock);
    return hasWork || readingKey.isNotEmpty();
}

void QuickPeaks::run()
{
    while (! threadShouldExit())
    {
        juce::String key;
        stream::SampleSource source;
        int gen = 0;
        {
            const juce::ScopedLock sl (lock);
            if (hasWork)
            {
                key = wantedKey;
                source = wanted;
                gen = generation.load();
                hasWork = false;
                readingKey = key;
            }
        }

        if (key.isEmpty())
        {
            wait (-1);
            continue;
        }

        auto summary = std::make_shared<Summary>();
        summary->key = key;
        const auto abandoned = [&] { return threadShouldExit() || generation.load() != gen; };

        if (auto reader = stream::makeFileReaderSource()->open (source); reader == nullptr || reader->lengthInFrames <= 0)
        {
            summary->error = "The sound's file could not be read.";
        }
        else
        {
            summary->frames = reader->lengthInFrames;
            summary->rate = reader->sampleRate;
            summary->bucketFrames = bucketFor (summary->frames);
            const auto buckets = (size_t) (summary->frames / summary->bucketFrames + 1);
            summary->low.reserve (buckets);
            summary->high.reserve (buckets);
            summary->rms.reserve (buckets);

            const auto channels = stream::storedChannels (reader->numChannels);
            juce::AudioBuffer<float> buffer (channels, chunkFrames);
            Accumulator acc { *summary };
            for (std::int64_t at = 0; at < summary->frames && ! abandoned(); at += chunkFrames)
            {
                const auto n = (int) std::min<std::int64_t> (chunkFrames, summary->frames - at);
                if (! stream::readFrames (*reader, buffer.getArrayOfWritePointers(), channels, at, n))
                {
                    summary->error = "The sound's file could not be read to its end.";
                    break;
                }
                acc.add (buffer.getArrayOfReadPointers(), channels, n);
            }
            acc.flush();
        }

        const juce::ScopedLock sl (lock);
        readingKey = {};
        if (! abandoned())
            finished = std::move (summary);
    }
}

} // namespace agate::ui
