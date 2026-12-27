#pragma once

#include "dsp/blocks/BlockPlayer.h"
#include "reduction/ChainRun.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <numbers>

// A host that plays a song through the chain, and the hand-made cut Blocks is measured against.
namespace halite::testing
{

namespace blocks = dsp::blocks;

/** A song's audio, sample 0 at song position `origin`; silence outside. */
struct SongAudio
{
    Channels channels;
    std::int64_t origin = 0;

    float at (size_t channel, std::int64_t position) const
    {
        const auto i = position - origin;
        return i >= 0 && i < (std::int64_t) channels[channel].size() ? channels[channel][(size_t) i] : 0.0f;
    }
};

/** The columns a scan keeps: the feed's records' peaks, `phase` samples off the song's grid, each in the column of its centre. */
inline blocks::Stretch scanned (const SongAudio& song, double rate, double from, double to, int phase = 0)
{
    blocks::Stretch s;
    s.firstColumn = std::llround (from / blocks::columnSeconds);
    s.columns.resize ((size_t) (std::llround (to / blocks::columnSeconds) - s.firstColumn));
    std::vector<float> peaks (s.columns.size(), 0.0f);
    const auto length = 32 * std::max (1, (int) std::ceil (rate / 50000.0));
    const auto end = (std::int64_t) (to * rate);
    for (auto start = (std::int64_t) std::floor (from * rate) - length + phase; start < end; start += length)
    {
        const auto column = (std::int64_t) std::floor (((double) start + 0.5 * length) / rate / blocks::columnSeconds) - s.firstColumn;
        if (column < 0 || column >= (std::int64_t) peaks.size())
            continue;
        for (size_t c = 0; c < song.channels.size(); ++c)
            for (auto i = start; i < start + length; ++i)
                peaks[(size_t) column] = std::max (peaks[(size_t) column], std::abs (song.at (c, i)));
    }
    for (size_t c = 0; c < peaks.size(); ++c)
        s.columns[c].peak = peaks[c] > 0.0f ? blocks::toByte (20.0f * std::log10 (peaks[c])) : (std::uint8_t) 0;
    return s;
}

inline blocks::Block blockAt (double start, double end, float levelDb, float trimDb = 0.0f)
{
    blocks::Block b;
    b.start = b.foundStart = start;
    b.end = b.foundEnd = end;
    b.levelDb = levelDb;
    b.trimDb = trimDb;
    return b;
}

inline std::unique_ptr<blocks::Plan> planOf (std::vector<blocks::Block> list, std::vector<blocks::Stretch> stretches,
                                             Detection detection = Detection::voice, const blocks::Options& options = {})
{
    auto plan = std::make_unique<blocks::Plan>();
    plan->blocks = std::move (list);
    plan->stretches = std::move (stretches);
    plan->detection = detection;
    plan->options = options;
    return plan;
}

/** The chain and the transport it is played with. */
struct Host
{
    double rate;
    dsp::ChainSettings settings;
    std::vector<int> sizes { 512 };     // cycled
    dsp::HaliteChain chain;
    std::int64_t position = 0;
    bool playing = true, known = true;
    size_t turn = 0;
    std::vector<std::int64_t> played;   // the song position of every sample so far
    std::function<void (std::int64_t)> beforeBlock;     // with the block's song position

    explicit Host (double r, LatencyMode latency = LatencyMode::normal) : rate (r)
    {
        settings.blocksOn = true;
        settings.detector.latency = latency;
        chain.prepare (rate, 4096, 2, latency);
    }

    int latency() const { return dsp::HaliteChain::latencySamples (settings.detector.latency, rate); }

    /** The next n samples of the song from `position` on, appended to `out`. */
    void play (const SongAudio& song, int n, Channels& out)
    {
        const juce::ScopedNoDenormals noDenormals;
        out.resize (song.channels.size());
        for (int done = 0; done < n;)
        {
            if (beforeBlock)
                beforeBlock (position);
            const auto len = std::min (sizes[turn++ % sizes.size()], n - done);
            std::array<float*, 2> channels {};
            const auto at = out[0].size();
            for (size_t c = 0; c < out.size(); ++c)
            {
                out[c].resize (at + (size_t) len);
                for (int i = 0; i < len; ++i)
                    out[c][at + (size_t) i] = song.at (c, position + i);
                channels[c] = out[c].data() + at;
            }
            chain.process (channels.data(), (int) out.size(), len, settings, nullptr, 0, { position, known, playing });
            for (int i = 0; i < len; ++i)
                played.push_back (position + i);
            position += len;
            done += len;
        }
    }

    Channels play (const SongAudio& song, int n)
    {
        Channels out;
        play (song, n, out);
        return out;
    }
};

/** A cut's crossfade `length` long, `seconds` after its centre. */
inline double risen (double seconds, double length = blocks::fadeSeconds, blocks::FadeCurve curve = blocks::FadeCurve::smooth)
{
    const auto u = std::clamp (seconds / length + 0.5, 0.0, 1.0);
    return curve == blocks::FadeCurve::linear ? u : 0.5 - 0.5 * std::cos (std::numbers::pi * u);
}

/** What an engineer's cuts, crossfades and pulled-down pieces do to the sample at `seconds`. */
inline double handGain (const std::vector<blocks::Block>& list, double seconds, float thresholdDb, float rangeDb, const blocks::Options& o = {})
{
    auto depth = 0.0;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto& b = list[i];
        const auto fades = blocks::fadesOf (list, i, o.fadeMs);
        depth += (1.0 - std::pow (10.0, -(double) blocks::cutDb (b, thresholdDb, rangeDb) / 20.0)) * risen (seconds - b.start, fades.in, o.curve)
                 * risen (b.end - seconds, fades.out, o.curve);
    }
    return 1.0 - depth;
}

/** Farther than a fade and the B-spline's reach from every edge: the gain stands still there. */
inline bool isPlateau (const std::vector<blocks::Block>& list, double seconds, double rate, const blocks::Options& o = {})
{
    for (size_t i = 0; i < list.size(); ++i)
        if (const auto fades = blocks::fadesOf (list, i, o.fadeMs); std::abs (seconds - list[i].start) <= 0.5 * fades.in + 49.0 / rate
                                                                    || std::abs (seconds - list[i].end) <= 0.5 * fades.out + 49.0 / rate)
            return false;
    return true;
}

} // namespace halite::testing
