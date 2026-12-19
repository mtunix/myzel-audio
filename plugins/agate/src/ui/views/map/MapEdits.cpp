#include "ui/views/map/MapEdits.h"

#include "dsp/engine/InstrumentModel.h"

#include <algorithm>
#include <numeric>

namespace agate::ui::mapedit
{

namespace
{
    engine::Zone* findZone (engine::Instrument& instrument, const juce::String& id) noexcept
    {
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == id)
                    return &z;
        return nullptr;
    }

    const engine::Zone* findZone (const engine::Instrument& instrument, const juce::String& id) noexcept
    {
        return findZone (const_cast<engine::Instrument&> (instrument), id);
    }

    std::vector<engine::Zone*> zonesOf (engine::Instrument& instrument, const std::vector<juce::String>& ids)
    {
        std::vector<engine::Zone*> zones;
        for (const auto& id : ids)
            if (auto* z = findZone (instrument, id); z != nullptr && std::find (zones.begin(), zones.end(), z) == zones.end())
                zones.push_back (z);
        return zones;
    }

    void shift (engine::Zone& z, juce::Point<int> d) noexcept
    {
        z.keyLo += d.x;
        z.keyHi += d.x;
        z.rootKey = juce::jlimit (0, 127, z.rootKey + d.x);
        z.velLo += d.y;
        z.velHi += d.y;
    }
}

int snapLower (int velocity) noexcept
{
    return juce::jlimit (1, 121, (int) std::lround ((double) (velocity - 1) / 8.0) * 8 + 1);
}

int snapUpper (int velocity) noexcept
{
    return juce::jlimit (8, 127, (int) std::lround ((double) velocity / 8.0) * 8);
}

void resizeEdge (engine::Instrument& instrument, const std::vector<juce::String>& ids, Edge edge, int delta)
{
    for (auto* z : zonesOf (instrument, ids))
        switch (edge)
        {
            case Edge::left:   z->keyLo = juce::jlimit (0, z->keyHi, z->keyLo + delta); break;
            case Edge::right:  z->keyHi = juce::jlimit (z->keyLo, 127, z->keyHi + delta); break;
            case Edge::top:    z->velHi = juce::jlimit (z->velLo, 127, z->velHi + delta); break;
            case Edge::bottom: z->velLo = juce::jlimit (1, z->velHi, z->velLo + delta); break;
            case Edge::none:   break;
        }
}

juce::Point<int> clampMove (const engine::Instrument& instrument, const std::vector<juce::String>& ids, juce::Point<int> d)
{
    auto minKey = 127, maxKey = 0, minVel = 127, maxVel = 1;
    auto any = false;
    for (const auto& id : ids)
        if (const auto* z = findZone (instrument, id))
        {
            any = true;
            minKey = std::min (minKey, z->keyLo);
            maxKey = std::max (maxKey, z->keyHi);
            minVel = std::min (minVel, z->velLo);
            maxVel = std::max (maxVel, z->velHi);
        }
    if (! any)
        return {};
    return { juce::jlimit (-minKey, 127 - maxKey, d.x), juce::jlimit (1 - minVel, 127 - maxVel, d.y) };
}

void move (engine::Instrument& instrument, const std::vector<juce::String>& ids, juce::Point<int> d)
{
    d = clampMove (instrument, ids, d);
    for (auto* z : zonesOf (instrument, ids))
        shift (*z, d);
}

std::vector<Copy> planCopies (const engine::Instrument& instrument, const std::vector<juce::String>& ids, juce::Random& random)
{
    auto taken = engine::idsOf (instrument, engine::IdKind::zone);
    std::vector<Copy> copies;
    for (const auto& id : ids)
        if (findZone (instrument, id) != nullptr)
        {
            auto newId = engine::drawId (engine::IdKind::zone, random, [&taken] (const juce::String& s) { return taken.contains (s); });
            taken.add (newId);
            copies.push_back ({ id, newId, engine::newHandle() });
        }
    return copies;
}

void copy (engine::Instrument& instrument, const std::vector<Copy>& copies, juce::Point<int> d)
{
    std::vector<juce::String> from;
    for (const auto& c : copies)
        from.push_back (c.from);
    d = clampMove (instrument, from, d);

    for (const auto& c : copies)
        for (auto& g : instrument.groups)
        {
            const auto it = std::find_if (g.zones.begin(), g.zones.end(), [&c] (const engine::Zone& z) { return z.id == c.from; });
            if (it == g.zones.end())
                continue;
            auto z = *it;
            z.id = c.id;
            z.handle = c.handle;
            shift (z, d);
            g.zones.push_back (std::move (z));
            break;
        }
}

void stack (engine::Instrument& instrument, const std::vector<juce::String>& ids)
{
    auto zones = zonesOf (instrument, ids);
    if (zones.size() < 2)
        return;

    const auto keyLo = zones.front()->keyLo, keyHi = zones.front()->keyHi;
    std::vector<size_t> order (zones.size());
    std::iota (order.begin(), order.end(), size_t (0));
    std::stable_sort (order.begin(), order.end(), [&zones] (size_t a, size_t b)
    {
        const auto* x = zones[a];
        const auto* y = zones[b];
        return std::tie (x->velLo, x->velHi) < std::tie (y->velLo, y->velHi);
    });

    const auto n = (int) zones.size();
    for (int i = 0; i < n; ++i)
    {
        auto* z = zones[order[(size_t) i]];
        z->keyLo = keyLo;
        z->keyHi = keyHi;
        z->velLo = std::min (127, 1 + (i * 127) / n);
        z->velHi = std::max (z->velLo, ((i + 1) * 127) / n);
    }
}

void spread (engine::Instrument& instrument, const std::vector<juce::String>& ids)
{
    auto zones = zonesOf (instrument, ids);
    if (zones.size() < 2)
        return;

    std::vector<size_t> order (zones.size());
    std::iota (order.begin(), order.end(), size_t (0));
    std::stable_sort (order.begin(), order.end(), [&zones] (size_t a, size_t b)
    {
        return std::tie (zones[a]->rootKey, zones[a]->velLo) < std::tie (zones[b]->rootKey, zones[b]->velLo);
    });

    auto extentLo = 127, extentHi = 0;
    for (const auto* z : zones)
    {
        extentLo = std::min (extentLo, z->keyLo);
        extentHi = std::max (extentHi, z->keyHi);
    }

    auto distinct = true;
    for (size_t i = 1; i < order.size(); ++i)
        distinct = distinct && zones[order[i]]->rootKey != zones[order[i - 1]]->rootKey;

    const auto n = (int) zones.size();
    if (distinct)
    {
        for (int i = 0; i < n; ++i)
        {
            auto* z = zones[order[(size_t) i]];
            const auto root = z->rootKey;
            z->keyLo = i == 0 ? std::min (extentLo, root) : (zones[order[(size_t) i - 1]]->rootKey + root) / 2 + 1;
            z->keyHi = i == n - 1 ? std::max (extentHi, root) : (root + zones[order[(size_t) i + 1]]->rootKey) / 2;
            z->velLo = 1;
            z->velHi = 127;
        }
        return;
    }

    const auto first = std::min (extentLo, 128 - n);
    for (int i = 0; i < n; ++i)
    {
        auto* z = zones[order[(size_t) i]];
        const auto key = std::max (0, first + i);
        z->rootKey = juce::jlimit (0, 127, z->rootKey + key - z->keyLo);
        z->keyLo = key;
        z->keyHi = key;
        z->velLo = 1;
        z->velHi = 127;
    }
}

} // namespace agate::ui::mapedit
