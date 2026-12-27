#include "dsp/analysis/Drop.h"

#include "dsp/analysis/Loudness.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>

namespace agate::analysis
{

namespace
{
    std::optional<int> confidentKey (const DropFile& f)
    {
        if (f.pitch && f.pitch->confident)
            return f.pitch->rootKey;
        return std::nullopt;
    }

    /** The token position at which this name and another of the drop differ alone, if that token is a number in both. */
    bool numberedSetAt (const std::vector<ParsedName>& names, std::size_t self, int position)
    {
        const auto& a = names[self];
        for (std::size_t g = 0; g < names.size(); ++g)
        {
            if (g == self || names[g].tokens.size() != a.tokens.size())
                continue;
            const auto& b = names[g];
            bool onlyThere = b.tokens[(std::size_t) position] != a.tokens[(std::size_t) position];
            for (std::size_t t = 0; t < a.tokens.size() && onlyThere; ++t)
                if ((int) t != position && a.tokens[t] != b.tokens[t])
                    onlyThere = false;
            if (onlyThere && std::find (b.numberPositions.begin(), b.numberPositions.end(), position) != b.numberPositions.end())
                return true;
        }
        return false;
    }

    std::vector<engine::IntRange> evenRanges (std::size_t n)
    {
        std::vector<engine::IntRange> r (n);
        int previous = 0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto hi = (int) std::lround (127.0 * (double) (i + 1) / (double) n);
            r[i] = { previous + 1, std::max (previous + 1, hi) };
            previous = r[i].hi;
        }
        return r;
    }

    std::vector<engine::IntRange> proportionalRanges (const std::vector<double>& attackInOrder)
    {
        const auto n = attackInOrder.size();
        const auto top = *std::max_element (attackInOrder.begin(), attackInOrder.end());
        std::vector<double> centre (n);
        for (std::size_t i = 0; i < n; ++i)
            centre[i] = 127.0 * std::pow (10.0, (attackInOrder[i] - top) / 40.0);
        std::vector<engine::IntRange> r (n);
        int lo = 1;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto room = (int) (n - 1 - i);
            auto hi = i + 1 == n ? 127 : (int) std::lround (0.5 * (centre[i] + centre[i + 1]));
            hi = std::clamp (hi, lo, 127 - room);
            r[i] = { lo, hi };
            lo = hi + 1;
        }
        return r;
    }
}

int voteNameShift (const std::vector<DropFile>& files, MiddleC setting)
{
    int voters = 0;
    std::map<int, int> votes;
    for (const auto& f : files)
    {
        const auto analysed = confidentKey (f);
        const auto parsed = parseName (f.name);
        if (! analysed || ! parsed.note)
            continue;
        ++voters;
        const auto off = *analysed - parsed.note->c3Key();
        const auto shift = 12 * (int) std::lround (off / 12.0);
        if (std::abs (off - shift) <= 1)
            ++votes[shift];
    }

    const auto own = shiftOf (setting);
    if (voters < 3)
        return own;
    // A few files can share an octave error of the analysis's own (organs); a large set hardly does.
    for (const auto& [shift, count] : votes)
        if (shift != shiftOf (MiddleC::c3) && shift != shiftOf (MiddleC::c4) && count >= 8 && 4 * count >= 3 * voters)
            return shift;
    const auto c3 = votes[shiftOf (MiddleC::c3)], c4 = votes[shiftOf (MiddleC::c4)];
    if (c3 == c4)
        return own;
    return shiftOf (c3 > c4 ? MiddleC::c3 : MiddleC::c4);
}

std::vector<std::optional<int>> resolveNameKeys (const std::vector<DropFile>& files, MiddleC setting)
{
    const auto shift = voteNameShift (files, setting);
    std::vector<ParsedName> names;
    names.reserve (files.size());
    for (const auto& f : files)
        names.push_back (parseName (f.name));

    std::vector<std::optional<int>> keys (files.size());
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const auto& n = names[i];
        if (n.note)
        {
            if (const auto k = n.note->c3Key() + shift; k >= 0 && k <= 127)
                keys[i] = k;
            continue;
        }

        std::optional<int> candidate;
        // A lone number is a key only when a confident analysis can confirm it or the drop numbers its files there.
        if (n.numbers.size() == 1)
        {
            if (confidentKey (files[i]).has_value() || numberedSetAt (names, i, n.numberPositions.front()))
                candidate = n.numbers.front();
        }
        else
        {
            int found = 0;
            for (std::size_t j = 0; j < n.numbers.size(); ++j)
                if (numberedSetAt (names, i, n.numberPositions[j]))
                {
                    ++found;
                    candidate = n.numbers[j];
                }
            if (found != 1)
                candidate.reset();
        }
        if (! candidate)
            continue;
        const auto analysed = confidentKey (files[i]);
        if (! analysed || std::abs (*analysed - *candidate) <= 1)
            keys[i] = candidate;
    }
    return keys;
}

std::vector<RootChoice> chooseRoots (const std::vector<DropFile>& files, const Options& options)
{
    const auto names = resolveNameKeys (files, options.middleC);
    std::vector<RootChoice> out (files.size());
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const auto& f = files[i];
        auto& c = out[i];
        c.headerKey = f.header.unityNote;
        c.nameKey = names[i];
        c.analysisKey = confidentKey (f);
        c.unconfident = f.pitch && ! f.pitch->confident;

        for (auto source : options.rootOrder)
        {
            if (source == RootSource::header && c.headerKey)
            {
                c.rootKey = *c.headerKey;
                c.fineTune = f.header.fineTune;
            }
            else if (source == RootSource::name && c.nameKey)
            {
                c.rootKey = *c.nameKey;
                c.fineTune = 0.0f;
            }
            else if (source == RootSource::analysis && c.analysisKey)
            {
                c.rootKey = *c.analysisKey;
                c.fineTune = f.pitch->fineTune;
            }
            else
                continue;
            c.source = source;
            break;
        }
        c.disagree = c.analysisKey && c.source && *c.source != RootSource::analysis && std::abs (c.rootKey - *c.analysisKey) > 1;
    }
    return out;
}

std::vector<engine::IntRange> chromaticKeyRanges (const std::vector<int>& roots)
{
    std::vector<int> distinct (roots);
    std::sort (distinct.begin(), distinct.end());
    distinct.erase (std::unique (distinct.begin(), distinct.end()), distinct.end());

    std::vector<engine::IntRange> out;
    out.reserve (roots.size());
    for (auto r : roots)
    {
        const auto i = (std::size_t) (std::lower_bound (distinct.begin(), distinct.end(), r) - distinct.begin());
        // The midpoint key goes to the lower root.
        const auto lo = i == 0 ? 0 : (distinct[i - 1] + r) / 2 + 1;
        const auto hi = i + 1 == distinct.size() ? 127 : (r + distinct[i + 1]) / 2;
        out.push_back ({ std::clamp (lo, 0, 127), std::clamp (hi, 0, 127) });
    }
    return out;
}

Layering layerStack (const std::vector<DropFile>& files, const Options& options)
{
    Layering out;
    const auto n = files.size();
    out.order.resize (n);
    std::iota (out.order.begin(), out.order.end(), 0);
    out.ranges.assign (n, engine::IntRange { 1, 127 });
    if (n == 0)
        return out;

    auto sortBy = [&] (auto key)
    {
        std::stable_sort (out.order.begin(), out.order.end(), [&] (int a, int b) { return key (a) < key (b); });
    };

    for (auto source : options.layerOrder)
    {
        if (source == LayerSource::header)
        {
            const auto all = std::all_of (files.begin(), files.end(), [] (const DropFile& f) { return f.header.velocity.has_value(); });
            const auto allFull = std::all_of (files.begin(), files.end(), [] (const DropFile& f)
                                              { return f.header.velocity && f.header.velocity->lo <= 1 && f.header.velocity->hi >= 127; });
            if (! all || allFull)
                continue;
            sortBy ([&] (int i) { return files[(std::size_t) i].header.velocity->lo; });
            for (std::size_t i = 0; i < n; ++i)
                out.ranges[i] = *files[i].header.velocity;
            out.source = source;
            return out;
        }
        if (source == LayerSource::name)
        {
            std::vector<DynamicMark> marks;
            for (const auto& f : files)
                if (auto d = parseName (f.name).dynamic)
                    marks.push_back (*d);
            if (marks.size() != n)
                continue;
            const auto sameKind = std::all_of (marks.begin(), marks.end(), [&] (const DynamicMark& m) { return m.kind == marks.front().kind; });
            std::vector<int> ranks;
            for (const auto& m : marks)
                ranks.push_back (m.rank);
            std::sort (ranks.begin(), ranks.end());
            if (! sameKind || std::adjacent_find (ranks.begin(), ranks.end()) != ranks.end())
                continue;
            sortBy ([&] (int i) { return marks[(std::size_t) i].rank; });
            out.source = source;
            break;
        }
        if (source == LayerSource::loudness)
        {
            const auto all = std::all_of (files.begin(), files.end(), [] (const DropFile& f) { return f.loudness && std::isfinite (f.loudness->attack); });
            if (! all)
                continue;
            auto lo = files.front().loudness->attack, hi = lo;
            for (const auto& f : files)
            {
                lo = std::min (lo, f.loudness->attack);
                hi = std::max (hi, f.loudness->attack);
            }
            if (n >= 2 && hi - lo < 2.0)
            {
                // A normalised library: the attack's brightness orders it, and the stack is flagged.
                sortBy ([&] (int i) { return files[(std::size_t) i].loudness->centroid; });
                out.orderUncertain = true;
            }
            else
                sortBy ([&] (int i) { return files[(std::size_t) i].loudness->attack; });
            out.source = source;
            break;
        }
    }

    std::vector<engine::IntRange> inOrder;
    const auto proportional = options.ranges == LayerRanges::loudnessProportional
                              && std::all_of (files.begin(), files.end(), [] (const DropFile& f) { return f.loudness && std::isfinite (f.loudness->attack); });
    if (proportional && ! out.orderUncertain)
    {
        std::vector<double> attack;
        for (auto i : out.order)
            attack.push_back (files[(std::size_t) i].loudness->attack);
        inOrder = proportionalRanges (attack);
    }
    else
        inOrder = evenRanges (n);
    for (std::size_t k = 0; k < n; ++k)
        out.ranges[(std::size_t) out.order[k]] = inOrder[k];
    return out;
}

std::vector<float> normaliseLevels (const std::vector<double>& integrated, double target, bool keepStackBalance)
{
    std::vector<float> out;
    out.reserve (integrated.size());
    if (keepStackBalance)
    {
        auto loudest = -std::numeric_limits<double>::infinity();
        for (auto v : integrated)
            if (std::isfinite (v))
                loudest = std::max (loudest, v);
        const auto gain = std::isfinite (loudest) ? (float) std::clamp (target - loudest, -96.0, 24.0) : 0.0f;
        out.assign (integrated.size(), gain);
        return out;
    }
    for (auto v : integrated)
        out.push_back (std::isfinite (v) ? (float) std::clamp (target - v, -96.0, 24.0) : 0.0f);
    return out;
}

std::vector<float> normaliseLevels (const std::vector<LoudnessResult>& layers, double target, bool keepStackBalance)
{
    std::vector<float> out;
    out.reserve (layers.size());
    if (keepStackBalance)
    {
        const LoudnessResult* loudest = nullptr;
        for (const auto& l : layers)
            if (std::isfinite (l.integrated) && (loudest == nullptr || l.integrated > loudest->integrated))
                loudest = &l;
        out.assign (layers.size(), loudest != nullptr ? normaliseGainDb (*loudest, target) : 0.0f);
        return out;
    }
    for (const auto& l : layers)
        out.push_back (normaliseGainDb (l, target));
    return out;
}

void applyRoot (engine::Zone& zone, const RootChoice& choice, std::uint32_t locked)
{
    if ((locked & FieldGroup::rootAndTune) != 0 || ! choice.source.has_value())
        return;
    zone.rootKey = choice.rootKey;
    zone.fineTune = std::clamp (choice.fineTune, -100.0f, 100.0f);
}

bool applyCrop (engine::Zone& zone, const CropResult& crop, std::uint32_t locked)
{
    if ((locked & FieldGroup::region) != 0 || crop.silent)
        return false;
    zone.start = crop.start;
    zone.end = crop.end;
    zone.fadeIn = crop.fadeIn;
    zone.fadeOut = crop.fadeOut;
    zone.anchor = std::clamp (zone.anchor, zone.start, std::max (zone.start, zone.end - 1));
    const auto& loop = zone.loop;
    const auto loopEnd = loop.end < 0 ? std::numeric_limits<std::int64_t>::max() : loop.end;
    if (loop.mode != engine::LoopMode::off && (loop.start < crop.start || loopEnd > crop.end) && (locked & FieldGroup::loopGroup) == 0)
    {
        zone.loop = engine::LoopSettings {};
        return true;
    }
    return false;
}

void applyHeaderLoop (engine::Zone& zone, const HeaderData& header, std::uint32_t locked)
{
    if ((locked & FieldGroup::loopGroup) != 0 || ! header.loop)
        return;
    zone.loop = *header.loop;
}

} // namespace agate::analysis
