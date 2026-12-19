#include "dsp/analysis/ZonePerNote.h"

#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/Loudness.h"
#include "dsp/analysis/Onsets.h"
#include "dsp/analysis/Pitch.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace agate::analysis
{

namespace
{
    /** Drop.cpp's even velocity ranges, quietest first. */
    engine::IntRange evenRange (size_t i, size_t n)
    {
        const auto lo = i == 0 ? 1 : (int) std::lround (127.0 * (double) i / (double) n) + 1;
        const auto hi = (int) std::lround (127.0 * (double) (i + 1) / (double) n);
        return { lo, std::max (lo, hi) };
    }

    Audio slice (const Audio& audio, std::int64_t from, std::int64_t to)
    {
        Audio out;
        out.rate = audio.rate;
        out.offset = audio.offset + from;
        for (const auto& ch : audio.channels)
            out.channels.emplace_back (ch.begin() + from, ch.begin() + to);
        out.mono.assign (audio.mono.begin() + from, audio.mono.begin() + to);
        return out;
    }
} // namespace

std::vector<std::int64_t> pitchSplits (const std::vector<double>& f0, double hopSeconds, double rate)
{
    std::vector<std::int64_t> out;
    if (f0.empty() || hopSeconds <= 0.0)
        return out;

    // The 50 ms running median of the voiced frames, in cents.
    const auto half = std::max<std::int64_t> (1, std::llround (0.025 / hopSeconds));
    const auto hold = std::max<std::int64_t> (1, std::llround (0.080 / hopSeconds));
    const auto n = (std::int64_t) f0.size();
    std::vector<double> median ((size_t) n, std::nan (""));
    std::vector<double> window;
    for (std::int64_t i = 0; i < n; ++i)
    {
        window.clear();
        for (auto j = std::max<std::int64_t> (0, i - half); j <= std::min (n - 1, i + half); ++j)
            if (f0[(size_t) j] > 0.0)
                window.push_back (1200.0 * std::log2 (f0[(size_t) j] / 440.0));
        if (window.size() * 2 <= (size_t) (2 * half))
            continue;
        std::nth_element (window.begin(), window.begin() + (std::ptrdiff_t) (window.size() / 2), window.end());
        median[(size_t) i] = window[window.size() / 2];
    }

    // A move of more than 80 cents from the held pitch that stays at least 80 ms is a new note.
    double held = std::nan ("");
    for (std::int64_t i = 0; i < n; ++i)
    {
        const auto m = median[(size_t) i];
        if (std::isnan (m))
            continue;
        if (std::isnan (held))
        {
            held = m;
            continue;
        }
        if (std::abs (m - held) <= 80.0)
            continue;
        bool stays = i + hold <= n;
        for (auto j = i; j < i + hold && stays; ++j)
            stays = ! std::isnan (median[(size_t) j]) && std::abs (median[(size_t) j] - m) <= 80.0;
        if (stays)
        {
            out.push_back ((std::int64_t) std::llround ((double) i * hopSeconds * rate));
            held = m;
        }
    }
    return out;
}

std::vector<NoteZone> zonePerNote (const Audio& audio, const ZonePerNoteOptions& o, const PitchTrack& track, const CancelToken& cancel)
{
    const auto n = audio.frames();
    const auto rate = audio.rate;
    if (n <= 0 || rate <= 0.0)
        return {};

    const auto odf = superFlux (audio.mono, rate, nullptr, cancel);
    if (cancel.cancelled())
        return {};
    // Inside a held note the flux still fires on bow changes, vibrato and tremolo: an onset splits only
    // where the level rises, as a new note does (NOTES.md, Zone per note, M2).
    const auto window = std::max<std::int64_t> (1, std::llround (0.05 * rate));
    const auto energy = [&] (std::int64_t from, std::int64_t to)
    {
        double e = 1.0e-20;
        for (auto i = std::max<std::int64_t> (0, from); i < std::min (n, to); ++i)
            e += (double) audio.mono[(size_t) i] * (double) audio.mono[(size_t) i];
        return e;
    };
    std::vector<std::pair<std::int64_t, bool>> starts { { 0, false } };       // frame, from silence alone
    for (const auto f : pickOnsets (odfPeaks (odf), deltaOf (o.sensitivity)))
    {
        const auto s = sliceStart (audio.mono, rate, f);
        if (10.0 * std::log10 (energy (s, s + window) / energy (s - window, s)) >= o.minRiseDb)
            starts.emplace_back (s, false);
    }
    // A soft note out of silence gives the flux too little to pass δ (pp layers' attacks peak at 0.05…0.4):
    // a rise above the crop threshold after a stretch below it starts a note too, 5 ms early as crop does.
    {
        const auto block = std::max<std::int64_t> (1, std::llround (0.001 * rate));
        float peak = 0.0f;
        for (const auto v : audio.mono)
            peak = std::max (peak, std::abs (v));
        const auto threshold = peak * (float) std::pow (10.0, (double) o.cropThresholdDb / 20.0);
        const auto quietBlocks = std::max<std::int64_t> (1, std::llround (o.minSilenceSeconds / 0.001));
        std::int64_t quiet = 0;
        for (std::int64_t b = 0; b * block < n; ++b)
        {
            float level = 0.0f;
            for (auto i = b * block; i < std::min (n, (b + 1) * block); ++i)
                level = std::max (level, std::abs (audio.mono[(size_t) i]));
            if (level <= threshold)
            {
                ++quiet;
                continue;
            }
            if (quiet >= quietBlocks && b * block > 0)
            {
                // A release tail flickering about the threshold is not a note: it must reach 12 dB above it within 300 ms.
                float ahead = 0.0f;
                for (auto i = b * block; i < std::min<std::int64_t> (n, b * block + std::llround (0.3 * rate)); ++i)
                    ahead = std::max (ahead, std::abs (audio.mono[(size_t) i]));
                if (ahead >= 4.0f * threshold)
                    starts.emplace_back (std::max<std::int64_t> (0, b * block - std::llround (0.005 * rate)), true);
            }
            quiet = 0;
        }
    }
    if (track)
    {
        double hop = 0.0;
        const auto f0 = track (audio.mono, rate, hop);
        for (const auto f : pitchSplits (f0, hop, rate))
            starts.emplace_back (f, false);
    }
    std::sort (starts.begin(), starts.end());

    const auto spacing = (std::int64_t) std::llround (o.minNoteSeconds * rate);
    std::vector<std::int64_t> merged;
    std::vector<bool> silenceOnly;
    for (const auto& [s, quiet] : starts)
    {
        if (s < 0 || s >= n)
            continue;
        if (merged.empty() || s - merged.back() > spacing)
        {
            merged.push_back (s);
            silenceOnly.push_back (quiet);
        }
        else if (! quiet)
            silenceOnly.back() = false;
    }

    const auto gap = (std::int64_t) std::llround (0.001 * rate);

    // A boundary from silence alone stands only for a pitched note: release noises, a gated or echoing
    // patch's pulses and a bow lift after a held note rise out of silence too.
    for (size_t i = merged.size(); i-- > 1;)
    {
        if (! silenceOnly[i])
            continue;
        if (cancel.cancelled())
            return {};
        const auto to = i + 1 < merged.size() ? std::max (merged[i] + 1, merged[i + 1] - gap) : n;
        const auto segment = slice (audio, merged[i], to);
        const auto crop = findCrop (segment, o.cropThresholdDb);
        const bool pitched = ! crop.silent && crop.end > crop.start
                          && analysePitch (slice (audio, crop.start - audio.offset, crop.end - audio.offset).mono, rate, {}, cancel).result.confident;
        if (! pitched)
        {
            merged.erase (merged.begin() + (std::ptrdiff_t) i);
            silenceOnly.erase (silenceOnly.begin() + (std::ptrdiff_t) i);
        }
    }
    std::map<std::pair<std::int64_t, std::int64_t>, std::optional<NoteZone>> analysed;
    const auto analyse = [&] (std::int64_t from, std::int64_t to) -> std::optional<NoteZone>
    {
        if (const auto it = analysed.find ({ from, to }); it != analysed.end())
            return it->second;
        const auto segment = slice (audio, from, to);
        const auto crop = findCrop (segment, o.cropThresholdDb);
        std::optional<NoteZone> out;
        if (! crop.silent && crop.end > crop.start)
        {
            NoteZone z;
            z.sliceStart = segment.offset;
            z.sliceEnd = segment.offset + segment.frames();
            z.start = crop.start;
            z.end = crop.end;
            z.fadeIn = crop.fadeIn;
            z.fadeOut = crop.fadeOut;
            const auto cropped = slice (audio, crop.start - audio.offset, crop.end - audio.offset);
            const auto pitch = analysePitch (cropped.mono, rate, {}, cancel).result;
            z.pitched = pitch.confident;
            z.rootKey = pitch.confident ? pitch.rootKey : o.dropKey;
            z.fineTune = pitch.confident ? pitch.fineTune : 0.0f;
            z.attackLufs = attackLoudness (cropped.channels, rate);
            out = z;
        }
        analysed[{ from, to }] = out;
        return out;
    };

    // A note's own afterlife is not a new note: an unpitched segment under 1.5 s after a pitched one (a
    // release noise, a note-off transient), or one under 0.5 s on the same root (an echo, a gated
    // patch's pulse), joins the note before it.
    std::vector<NoteZone> zones;
    for (int pass = 0; pass < 8; ++pass)
    {
        zones.clear();
        std::vector<size_t> boundary;
        for (size_t i = 0; i < merged.size(); ++i)
        {
            if (cancel.cancelled())
                return {};
            const auto to = i + 1 < merged.size() ? std::max (merged[i] + 1, merged[i + 1] - gap) : n;
            if (const auto z = analyse (merged[i], to))
            {
                zones.push_back (*z);
                boundary.push_back (i);
            }
        }
        std::vector<size_t> drop;
        for (size_t k = 1; k < zones.size(); ++k)
        {
            const auto& z = zones[k];
            const auto& previous = zones[k - 1];
            if (boundary[k] != boundary[k - 1] + 1 || ! previous.pitched)
                continue;
            const auto seconds = (double) (z.sliceEnd - z.sliceStart) / rate;
            if ((! z.pitched && seconds < 1.5) || (z.pitched && z.rootKey == previous.rootKey && seconds < 0.5))
            {
                drop.push_back (boundary[k]);
                ++k;
            }
        }
        if (drop.empty())
            break;
        for (auto it = drop.rbegin(); it != drop.rend(); ++it)
            merged.erase (merged.begin() + (std::ptrdiff_t) *it);
    }

    // Per root: quietest first; within 1 LU of a layer's quietest member, a round-robin member of it.
    std::map<int, std::vector<size_t>> byRoot;
    for (size_t i = 0; i < zones.size(); ++i)
        byRoot[zones[i].rootKey].push_back (i);

    std::vector<int> roots;
    for (auto& [root, members] : byRoot)
    {
        roots.push_back (root);
        std::stable_sort (members.begin(), members.end(), [&] (size_t a, size_t b) { return zones[a].attackLufs < zones[b].attackLufs; });
        std::vector<std::vector<size_t>> layers;
        for (const auto m : members)
        {
            if (layers.empty() || zones[m].attackLufs - zones[layers.back().front()].attackLufs > 1.0)
                layers.emplace_back();
            layers.back().push_back (m);
        }
        for (size_t l = 0; l < layers.size(); ++l)
            for (size_t k = 0; k < layers[l].size(); ++k)
            {
                auto& z = zones[layers[l][k]];
                z.layer = (int) l;
                z.velocities = evenRange (l, layers.size());
                z.roundRobin = layers[l].size() > 1 ? (int) k : 0;
                z.roundRobinCount = (int) layers[l].size();
            }
    }

    const auto keys = chromaticKeyRanges (roots);
    for (auto& z : zones)
        z.keys = keys[(size_t) (std::find (roots.begin(), roots.end(), z.rootKey) - roots.begin())];
    return zones;
}

} // namespace agate::analysis
