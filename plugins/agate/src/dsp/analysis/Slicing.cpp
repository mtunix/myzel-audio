#include "dsp/analysis/Slicing.h"

#include "dsp/analysis/Onsets.h"

#include <algorithm>
#include <cmath>

namespace agate::analysis
{

namespace
{
    /** The nearest onset within ±30 ms of f, else f. */
    std::int64_t snapped (std::int64_t f, const std::vector<std::int64_t>& onsets, double rate)
    {
        const auto reach = (std::int64_t) std::llround (0.03 * rate);
        auto best = f;
        auto bestDistance = reach + 1;
        const auto it = std::lower_bound (onsets.begin(), onsets.end(), f - reach);
        for (auto i = it; i != onsets.end() && *i <= f + reach; ++i)
            if (std::abs (*i - f) < bestDistance)
            {
                bestDistance = std::abs (*i - f);
                best = *i;
            }
        return best;
    }
} // namespace

FileTempo fileTempo (const HeaderData& header, const juce::String& fileName, double seconds, double hostBpm)
{
    if (header.tempo.has_value() && *header.tempo > 0.0)
        return { *header.tempo, FileTempo::Source::header };

    // A name token \d{2,3}(\.\d+)?\s?bpm, case-insensitive, 60 … 200.
    const auto name = juce::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension().toLowerCase();
    for (int at = name.indexOf ("bpm"); at >= 0; at = name.indexOf (at + 1, "bpm"))
    {
        auto end = at;
        if (end > 0 && name[end - 1] == ' ')
            --end;
        auto begin = end;
        while (begin > 0 && (juce::CharacterFunctions::isDigit (name[begin - 1]) || name[begin - 1] == '.'))
            --begin;
        const auto token = name.substring (begin, end);
        const auto whole = token.upToFirstOccurrenceOf (".", false, false);
        const bool wellFormed = whole.length() >= 2 && whole.length() <= 3 && token.indexOfChar ('.') == token.lastIndexOfChar ('.')
                             && ! token.endsWithChar ('.') && ! token.startsWithChar ('.');
        if (wellFormed && (begin == 0 || ! juce::CharacterFunctions::isDigit (name[begin - 1])))
        {
            const auto bpm = token.getDoubleValue();
            if (bpm >= 60.0 && bpm <= 200.0)
                return { bpm, FileTempo::Source::name };
        }
    }

    // Whole BPMs in 70 … 180 at which the length is a whole number of 4/4 bars within 1 %; the closest to 120.
    double best = 0.0;
    for (int bpm = 70; bpm <= 180 && seconds > 0.0; ++bpm)
    {
        const auto bars = seconds * (double) bpm / 240.0;
        const auto whole = std::round (bars);
        if (whole >= 1.0 && std::abs (bars - whole) <= 0.01 * whole && (best <= 0.0 || std::abs (bpm - 120.0) < std::abs (best - 120.0)))
            best = bpm;
    }
    if (best > 0.0)
        return { best, FileTempo::Source::length };
    return { hostBpm, FileTempo::Source::host };
}

std::vector<std::int64_t> selectOnsets (const std::vector<OnsetPeak>& peaks, float sensitivity, double rate)
{
    const auto delta = deltaOf (sensitivity);
    const auto spacing = 0.03 * rate;
    std::vector<std::int64_t> out;
    for (const auto& p : peaks)
    {
        if ((double) p.height < delta || (! out.empty() && (double) (p.frame - out.back()) <= spacing))
            continue;
        out.push_back (p.frame);
    }
    return out;
}

std::vector<std::int64_t> sliceStarts (const std::vector<OnsetPeak>& peaks, std::int64_t start, std::int64_t end, double rate,
                                       const SliceOptions& o, const FileTempo& tempo, const std::vector<std::int64_t>& manual)
{
    std::vector<std::int64_t> onsets;
    for (const auto f : selectOnsets (peaks, o.sensitivity, rate))
        if (f >= start && f < end)
            onsets.push_back (f);

    std::vector<std::int64_t> automatic;
    switch (o.mode)
    {
        case SliceMode::onsets:
            automatic = onsets;
            break;

        case SliceMode::equal:
        {
            const auto n = std::clamp (o.divisions, 2, 128);
            for (int k = 1; k < n; ++k)
            {
                const auto f = start + (std::int64_t) std::llround ((double) k * (double) (end - start) / (double) n);
                automatic.push_back (o.snap ? snapped (f, onsets, rate) : f);
            }
            break;
        }

        case SliceMode::beat:
        {
            const auto division = std::clamp (o.beatDivision, 4, 32);
            const auto step = 60.0 / std::max (1.0, tempo.bpm) * 4.0 / (double) division * rate;
            const auto anchor = onsets.empty() ? start : onsets.front();
            for (int k = 0;; ++k)
            {
                const auto f = anchor + (std::int64_t) std::llround ((double) k * step);
                if (f >= end)
                    break;
                automatic.push_back (o.snap ? snapped (f, onsets, rate) : f);
            }
            break;
        }
    }

    const auto near = (std::int64_t) std::llround (0.01 * rate);
    std::vector<std::int64_t> out { start };
    for (const auto m : manual)
        if (m > start && m < end)
            out.push_back (m);
    for (const auto f : automatic)
    {
        if (f <= start || f >= end)
            continue;
        const bool byMarker = std::any_of (manual.begin(), manual.end(), [&] (std::int64_t m) { return std::abs (m - f) <= near; });
        if (! byMarker)
            out.push_back (f);
    }
    std::sort (out.begin(), out.end());
    out.erase (std::unique (out.begin(), out.end()), out.end());
    return out;
}

} // namespace agate::analysis
