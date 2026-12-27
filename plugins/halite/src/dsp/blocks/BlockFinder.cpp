#include "dsp/blocks/BlockFinder.h"

#include "dsp/detector/Learn.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace halite::dsp::blocks
{

namespace
{
    /** One ess candidate, in records: the run over the floor and its loudest record. */
    struct Run
    {
        int first = 0, last = 0, peak = 0;
    };

    /** S through a running median `length` records long (odd; shorter at the ends), what is not a level as silence. */
    std::vector<float> cleaned (const std::vector<float>& db, int length)
    {
        std::vector<float> level (db.size());
        std::transform (db.begin(), db.end(), level.begin(),
                        [] (float x) { return std::isfinite (x) ? std::clamp (x, silentDb, 60.0f) : silentDb; });
        const auto half = length / 2;
        if (half == 0)
            return level;

        auto out = level;
        std::vector<float> window;
        for (int i = 0; i < (int) level.size(); ++i)
        {
            const auto reach = std::min ({ half, i, (int) level.size() - 1 - i });
            window.assign (level.begin() + (i - reach), level.begin() + (i + reach + 1));
            std::nth_element (window.begin(), window.begin() + reach, window.end());
            out[(size_t) i] = window[(size_t) reach];
        }
        return out;
    }

    /** Learn's candidates (EssCandidates), with where they lie. */
    std::vector<Run> candidatesIn (const std::vector<float>& level, double recordSeconds, Detection detection, const FinderTuning& t)
    {
        LearnTuning learn;
        learn.hangoverMs = t.hangoverMs;
        learn.minLengthMs = t.minLengthMs;
        const auto voice = detection == Detection::voice;
        const auto floor = voice ? t.floorDb : t.floorAbsDb;
        const auto split = voice ? 0.0f : learn.splitAbsDb;

        EssCandidates candidates;
        candidates.prepare (recordSeconds, learn);

        std::vector<Run> runs;
        Run open;
        const auto close = [&]
        {
            open.peak = (int) (std::max_element (level.begin() + open.first, level.begin() + open.last + 1) - level.begin());
            runs.push_back (open);
        };

        auto peakDb = 0.0f;
        for (int i = 0; i < (int) level.size(); ++i)
        {
            const auto wasOpen = candidates.open();
            if (candidates.push (level[(size_t) i], floor, split, peakDb))
                close();
            if (candidates.open())
            {
                if (! wasOpen)
                    open.first = i;
                open.last = open.first + candidates.lengthHops() - 1;
            }
        }
        if (candidates.flush (peakDb))
            close();
        return runs;
    }

    /** The quietest record between two runs, the middle one where several are. */
    int quietest (const std::vector<float>& level, int from, int to)
    {
        const auto lowest = std::min_element (level.begin() + from, level.begin() + to + 1);
        const auto isLowest = [&] (float x) { return x <= *lowest; };
        const auto first = lowest - level.begin();
        const auto end = std::find_if_not (lowest, level.begin() + to + 1, isLowest) - level.begin();
        return (int) ((first + end - 1) / 2);
    }

    /** From the peak in steps of `step`: the last record over `edgeDb` no farther than `limit`; dips up to `bridge` records long are crossed. */
    int walk (const std::vector<float>& level, int peak, int step, int limit, float edgeDb, int bridge)
    {
        auto last = peak;
        for (auto i = peak; i != limit + step && std::abs (i - last) <= bridge + 1; i += step)
            if (level[(size_t) i] >= edgeDb)
                last = i;
        return last;
    }

    std::vector<Column> columnsOf (const Recording& r, const std::vector<float>& level, std::int64_t firstColumn, std::int64_t endColumn)
    {
        const auto size = (int) level.size();
        const auto record = r.samplesPerRecord / r.sampleRate;
        std::vector<Column> columns ((size_t) (endColumn - firstColumn));
        for (size_t c = 0; c < columns.size(); ++c)
        {
            // Each record in the column its centre lies in; a column shorter than a record reads the one around its centre.
            const auto from = (double) (firstColumn + (std::int64_t) c) * columnSeconds - r.start();
            auto first = (int) std::ceil (from / record - 0.5), last = (int) std::ceil ((from + columnSeconds) / record - 0.5) - 1;
            if (last < first)
                first = last = (int) std::floor ((from + 0.5 * columnSeconds) / record);

            auto peak = 0.0f, sibilance = silentDb;
            for (auto i = std::clamp (first, 0, size - 1); i <= std::clamp (last, 0, size - 1); ++i)
            {
                sibilance = std::max (sibilance, level[(size_t) i]);
                if (const auto p = (size_t) i < r.inputPeak.size() ? std::abs (r.inputPeak[(size_t) i]) : 0.0f; std::isfinite (p))
                    peak = std::max (peak, p);
            }
            columns[c] = { peak > 0.0f ? toByte (20.0f * std::log10 (peak)) : (std::uint8_t) 0, toByte (sibilance) };
        }
        return columns;
    }
}

std::span<const Column> columnsIn (const Stretch& stretch, double start, double end) noexcept
{
    const auto indexFrom = [&] (double seconds)
    {
        const auto index = std::ceil (seconds / columnSeconds - 0.5) - (double) stretch.firstColumn;
        return (size_t) std::clamp (index, 0.0, (double) stretch.columns.size());
    };
    const auto from = indexFrom (start), to = indexFrom (end);
    return to > from ? std::span (stretch.columns).subspan (from, to - from) : std::span<const Column>();
}

float levelOf (std::span<const Column> columns, int guardMs) noexcept
{
    // A column holds its loudest record: a run that touches six fills four of them, 20 ms.
    std::array<std::uint8_t, Options::maxGuardMs / Options::guardStepMs + 2> most {};
    const auto steps = std::clamp (guardMs, 0, Options::maxGuardMs) / Options::guardStepMs;
    const auto largest = std::span (most).first (steps > 0 ? (size_t) steps + 2 : 1);
    for (const auto& c : columns)
        if (c.sibilance > largest.back())
        {
            largest.back() = c.sibilance;
            std::sort (largest.begin(), largest.end(), std::greater<>());
        }
    return columns.empty() ? toDb (0) : toDb (largest[std::min (columns.size(), largest.size()) - 1]);
}

Found findBlocks (const Recording& recording, Detection detection, const FinderTuning& t)
{
    Found found;
    if (recording.sibilanceDb.empty() || recording.samplesPerRecord <= 0 || ! (recording.sampleRate > 0.0))
        return found;

    constexpr auto rounding = 1.0e-6;
    found.stretch.firstColumn = (std::int64_t) std::ceil (recording.start() / columnSeconds - rounding);
    const auto endColumn = (std::int64_t) std::floor (recording.end() / columnSeconds + rounding);
    if (endColumn <= found.stretch.firstColumn)
        return found;

    const auto record = recording.samplesPerRecord / recording.sampleRate;
    const auto recordsIn = [record] (double ms) { return (int) std::lround (0.001 * ms / record); };
    const auto level = cleaned (recording.sibilanceDb, 2 * recordsIn (0.5 * t.medianMs) + 1);
    found.stretch.columns = columnsOf (recording, level, found.stretch.firstColumn, endColumn);

    const auto timeOf = [&] (double index) { return recording.start() + (index + 0.5) * record; };
    // Where the level passes edgeDb between two neighbouring records.
    const auto crossing = [&] (int inside, int outside, float edgeDb)
    {
        const auto a = level[(size_t) inside], b = level[(size_t) outside];
        const auto share = a > b ? std::clamp ((a - edgeDb) / (a - b), 0.0f, 1.0f) : 0.0f;
        return timeOf (inside + (outside - inside) * (double) share);
    };

    const auto runs = candidatesIn (level, record, detection, t);
    const auto size = (int) level.size(), bridge = recordsIn (t.hangoverMs);
    // Each ess keeps to its own side of the quietest place between it and the next, so no two blocks overlap.
    auto from = 0;
    for (size_t r = 0; r < runs.size(); ++r)
    {
        const auto to = r + 1 < runs.size() ? quietest (level, runs[r].last, runs[r + 1].first) : size - 1;
        const auto peak = runs[r].peak;
        const auto edgeDb = level[(size_t) peak] - t.edgeUnderPeakDb;
        const auto first = walk (level, peak, -1, from, edgeDb, bridge), last = walk (level, peak, 1, to, edgeDb, bridge);
        const auto low = std::max (found.stretch.start(), from == 0 ? recording.start() : timeOf (from));
        const auto high = std::min (found.stretch.end(), to == size - 1 ? recording.end() : timeOf (to));
        from = to;

        // An ess the recording cuts runs to its very end: the pads are for edges that were heard.
        Block b;
        b.start = first > 0 ? crossing (first, first - 1, edgeDb) - 0.001 * t.padStartMs : low;
        b.end = last < size - 1 ? crossing (last, last + 1, edgeDb) + 0.001 * t.padEndMs : high;
        b.start = std::clamp (b.start, low, std::max (low, high));
        b.end = std::clamp (b.end, low, std::max (low, high));
        if (const auto missing = minBlockSeconds - (b.end - b.start); missing > 0.0)
        {
            b.start = std::max (low, b.start - 0.5 * missing);
            b.end = std::min (high, b.start + minBlockSeconds);
            b.start = std::max (low, std::min (b.start, b.end - minBlockSeconds));
        }
        if (b.end - b.start < minBlockSeconds - 1.0e-9)
            continue;
        b.foundStart = b.start;
        b.foundEnd = b.end;
        b.levelDb = levelOf (columnsIn (found.stretch, b.start, b.end));
        found.blocks.push_back (b);
    }
    return found;
}

} // namespace halite::dsp::blocks
