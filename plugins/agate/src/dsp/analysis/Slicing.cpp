#include "dsp/analysis/Slicing.h"

#include "dsp/analysis/Names.h"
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

    // Seconds. Half a sample is 0.02 ms at 22.05 kHz; much more would let an odd count of bars fit by chance.
    constexpr double exactFit = 0.000025;

    /** A whole tempo at which a length is a whole number of 4/4 bars. */
    struct TempoFit
    {
        int bpm = 0;
        bool exact = false, doubling = false;
    };

    /** The likely tempi in 70 … 180 of a loop this long, the likeliest first (NOTES.md, Beat and equal divisions). */
    std::vector<TempoFit> tempiOf (double seconds)
    {
        std::vector<TempoFit> out;
        for (int bars = 1; seconds > 0.0 && bars * 240.0 / seconds <= 181.0; ++bars)
        {
            const auto tempo = bars * 240.0 / seconds;
            const auto bpm = juce::roundToInt (tempo);
            const auto exact = std::abs (bars * 240.0 / (double) bpm - seconds) <= exactFit;
            const TempoFit fit { bpm, exact, juce::isPowerOfTwo (bars) };
            if (bpm >= 70 && bpm <= 180 && (fit.exact || fit.doubling))
                out.push_back (fit);
        }
        std::stable_sort (out.begin(), out.end(), [] (const TempoFit& a, const TempoFit& b)
        {
            if (a.exact != b.exact)
                return a.exact;
            if (a.doubling != b.doubling)
                return a.doubling;
            return std::abs (a.bpm - 120) < std::abs (b.bpm - 120);
        });
        return out;
    }

    /** Whether the number stands in the text with no letter, digit or point against it. */
    bool standsAlone (const juce::String& text, int number)
    {
        const juce::String digits (number);
        const auto touches = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '.'; };
        for (int at = text.indexOf (digits); at >= 0; at = text.indexOf (at + 1, digits))
            if ((at == 0 || ! touches (text[at - 1])) && ! touches (text[at + digits.length()]))
                return true;
        return false;
    }

    /** The number alone in the text, 70 … 180, whose whole bars come closest to the length, if any come close enough. */
    std::optional<int> tempoAlone (const juce::String& text, double seconds, bool exactOnly)
    {
        std::optional<int> best;
        double bestOff = 0.0;
        for (int bpm = 70; bpm <= 180 && seconds > 0.0; ++bpm)
        {
            const auto bars = std::max (1.0, std::round (seconds * bpm / 240.0));
            const auto off = std::abs (seconds - bars * 240.0 / bpm);
            // A sloppy trim is some per cent of a short loop, and a fraction of a bar in a long one.
            const auto reach = exactOnly ? exactFit : std::min (0.015 * bars, 0.06) * 240.0 / bpm;
            if (off <= reach && (! best.has_value() || off < bestOff) && standsAlone (text, bpm))
            {
                best = bpm;
                bestOff = off;
            }
        }
        return best;
    }
} // namespace

FileTempo fileTempo (const HeaderData& header, const juce::String& fileName, double seconds, double hostBpm)
{
    if (header.tempo.has_value() && *header.tempo > 0.0)
        return { *header.tempo, FileTempo::Source::header };
    if (const auto named = tempoOfName (fileName); named && *named >= 60.0 && *named <= 200.0)
        return { *named, FileTempo::Source::name };

    const auto fits = tempiOf (seconds);
    const auto name = juce::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension();
    // A length that fits to the sample outweighs a number that only comes close: that one is a take or a key.
    if (const auto number = tempoAlone (name, seconds, ! fits.empty() && fits.front().exact))
        return { (double) *number, FileTempo::Source::name };
    if (! fits.empty())
        return { (double) fits.front().bpm, FileTempo::Source::length };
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
