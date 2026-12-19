#include "ui/views/sidebar/GroupsEdits.h"

#include "dsp/engine/InstrumentModel.h"

#include <algorithm>
#include <set>

namespace agate::ui::groupsEdit
{

namespace
{
    bool contains (const std::vector<juce::String>& ids, const juce::String& id)
    {
        return std::find (ids.begin(), ids.end(), id) != ids.end();
    }

    juce::String freeGroupName (const engine::Instrument& instrument)
    {
        for (int n = (int) instrument.groups.size() + 1;; ++n)
        {
            const auto name = "Group " + juce::String (n);
            if (std::none_of (instrument.groups.begin(), instrument.groups.end(), [&] (const auto& g) { return g.name == name; }))
                return name;
        }
    }

    juce::String copyName (const engine::Instrument& instrument, const juce::String& name)
    {
        auto candidate = name + " copy";
        for (int n = 2; std::any_of (instrument.groups.begin(), instrument.groups.end(), [&] (const auto& g) { return g.name == candidate; }); ++n)
            candidate = name + " copy " + juce::String (n);
        return candidate;
    }

    const char* const noteNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto enDash = juce::String::fromUTF8 ("\xe2\x80\x93");
}

juce::String addGroup (engine::Instrument& instrument, juce::Random& rng, int afterIndex)
{
    if ((int) instrument.groups.size() >= engine::maxGroups)
        return {};

    const auto ids = engine::idsOf (instrument, engine::IdKind::group);
    engine::Group g;
    g.id = engine::drawId (engine::IdKind::group, rng, [&] (const juce::String& id) { return ids.contains (id); });
    g.name = freeGroupName (instrument);

    const auto at = afterIndex < 0 || afterIndex >= (int) instrument.groups.size() ? (int) instrument.groups.size() : afterIndex + 1;
    g.tint = at > 0 ? instrument.groups[(size_t) at - 1].tint + 1 : 0;
    instrument.groups.insert (instrument.groups.begin() + at, std::move (g));
    engine::assignHandles (instrument);
    return instrument.groups[(size_t) at].id;
}

std::vector<juce::String> duplicateGroups (engine::Instrument& instrument, const std::vector<juce::String>& ids, juce::Random& rng)
{
    std::vector<juce::String> copies;
    for (const auto& id : ids)
    {
        const auto index = instrument.groupIndex (id);
        if (index < 0 || (int) instrument.groups.size() >= engine::maxGroups)
            continue;

        auto copy = instrument.groups[(size_t) index];
        copy.name = copyName (instrument, copy.name);
        copy.tint = copy.tint + 1;
        copy.handle = engine::noHandle;
        for (auto& z : copy.zones)
            z.handle = engine::noHandle;

        // pasteGroup appends, drawing new IDs for the group and every zone (each collides with its original).
        engine::pasteGroup (instrument, std::move (copy), rng);
        auto pasted = std::move (instrument.groups.back());
        instrument.groups.pop_back();
        copies.push_back (pasted.id);
        instrument.groups.insert (instrument.groups.begin() + index + 1, std::move (pasted));
    }
    return copies;
}

int deleteGroups (engine::Instrument& instrument, const std::vector<juce::String>& ids)
{
    const auto before = instrument.groups.size();
    instrument.groups.erase (std::remove_if (instrument.groups.begin(), instrument.groups.end(),
                                             [&] (const auto& g) { return contains (ids, g.id); }),
                             instrument.groups.end());
    return (int) (before - instrument.groups.size());
}

int deleteZones (engine::Instrument& instrument, const std::vector<juce::String>& ids)
{
    auto removed = 0;
    for (auto& g : instrument.groups)
    {
        const auto before = g.zones.size();
        g.zones.erase (std::remove_if (g.zones.begin(), g.zones.end(), [&] (const auto& z) { return contains (ids, z.id); }), g.zones.end());
        removed += (int) (before - g.zones.size());
    }
    return removed;
}

bool renameGroup (engine::Instrument& instrument, const juce::String& id, const juce::String& name)
{
    const auto trimmed = name.trim();
    const auto index = instrument.groupIndex (id);
    if (index < 0 || trimmed.isEmpty())
        return false;
    instrument.groups[(size_t) index].name = trimmed;
    return true;
}

void forGroups (engine::Instrument& instrument, const std::vector<juce::String>& ids, const std::function<void (engine::Group&)>& change)
{
    for (auto& g : instrument.groups)
        if (contains (ids, g.id))
            change (g);
}

juce::String newChainName (const engine::Instrument& instrument)
{
    std::set<juce::String> used;
    for (const auto& g : instrument.groups)
        if (g.rules.roundRobin.has_value())
            used.insert (g.rules.roundRobin->chain);
    for (int n = 1;; ++n)
        if (const auto name = "rr" + juce::String (n); used.count (name) == 0)
            return name;
}

void makeRoundRobinChain (engine::Instrument& instrument, const std::vector<juce::String>& ids, engine::RoundRobinMode mode)
{
    const auto chain = newChainName (instrument);
    const auto length = std::min ((int) ids.size(), engine::maxRoundRobinLength);
    for (int i = 0; i < length; ++i)
    {
        const auto index = instrument.groupIndex (ids[(size_t) i]);
        if (index < 0)
            continue;
        instrument.groups[(size_t) index].rules.roundRobin = engine::RoundRobinRule { chain, i + 1, length, mode };
    }
}

std::vector<juce::String> zonesOfGroups (const engine::Instrument& instrument, const std::vector<juce::String>& groupIds)
{
    std::vector<juce::String> ids;
    for (const auto& g : instrument.groups)
        if (contains (groupIds, g.id))
            for (const auto& z : g.zones)
                ids.push_back (z.id);
    return ids;
}

int clampShift (const engine::Instrument& instrument, const std::vector<juce::String>& zoneIds, Field field, int delta)
{
    auto lo = -1000, hi = 1000;
    for (const auto& g : instrument.groups)
        for (const auto& z : g.zones)
        {
            if (! contains (zoneIds, z.id))
                continue;
            switch (field)
            {
                case Field::keys:
                    lo = std::max (lo, -std::min (z.keyLo, z.rootKey));
                    hi = std::min (hi, 127 - std::max (z.keyHi, z.rootKey));
                    break;
                case Field::root:
                    lo = std::max (lo, -z.rootKey);
                    hi = std::min (hi, 127 - z.rootKey);
                    break;
                case Field::velocity:
                    lo = std::max (lo, 1 - z.velLo);
                    hi = std::min (hi, 127 - z.velHi);
                    break;
            }
        }
    return lo > hi ? 0 : juce::jlimit (lo, hi, delta);
}

void shiftZones (engine::Instrument& instrument, const std::vector<juce::String>& zoneIds, Field field, int delta)
{
    delta = clampShift (instrument, zoneIds, field, delta);
    if (delta == 0)
        return;
    for (auto& g : instrument.groups)
        for (auto& z : g.zones)
        {
            if (! contains (zoneIds, z.id))
                continue;
            switch (field)
            {
                case Field::keys:
                    z.keyLo += delta;
                    z.keyHi += delta;
                    z.rootKey += delta;
                    break;
                case Field::root:
                    z.rootKey += delta;
                    break;
                case Field::velocity:
                    z.velLo += delta;
                    z.velHi += delta;
                    break;
            }
        }
}

juce::String noteName (int key, bool middleCIsC3)
{
    key = juce::jlimit (0, 127, key);
    return juce::String (noteNames[key % 12]) + juce::String (key / 12 - (middleCIsC3 ? 2 : 1));
}

juce::String keyRange (int lo, int hi, bool middleCIsC3)
{
    return lo == hi ? noteName (lo, middleCIsC3) : noteName (lo, middleCIsC3) + enDash + noteName (hi, middleCIsC3);
}

std::optional<int> parseNote (const juce::String& text, bool middleCIsC3)
{
    const auto s = text.trim().toUpperCase();
    if (s.isEmpty())
        return std::nullopt;
    if (s.containsOnly ("0123456789"))
    {
        const auto n = s.getIntValue();
        return n >= 0 && n <= 127 ? std::optional<int> (n) : std::nullopt;
    }

    static const int base[] { 9, 11, 0, 2, 4, 5, 7 };      // A … G
    const auto letter = s[0];
    if (letter < 'A' || letter > 'G')
        return std::nullopt;
    auto pitch = base[letter - 'A'];
    auto rest = s.substring (1);
    if (rest.startsWith ("#"))
    {
        ++pitch;
        rest = rest.substring (1);
    }
    else if (rest.startsWith ("B"))
    {
        --pitch;
        rest = rest.substring (1);
    }
    if (rest.isEmpty() || ! rest.substring (rest[0] == '-' ? 1 : 0).containsOnly ("0123456789"))
        return std::nullopt;
    const auto key = pitch + (rest.getIntValue() + (middleCIsC3 ? 2 : 1)) * 12;
    return key >= 0 && key <= 127 ? std::optional<int> (key) : std::nullopt;
}

std::optional<std::pair<int, int>> parseKeyRange (const juce::String& text, bool middleCIsC3)
{
    auto s = text.trim().replace (enDash, " ").replace (" to ", " ");
    // A hyphen between two notes separates them; one directly after a note name's letter is an octave's minus.
    juce::StringArray parts;
    juce::String current;
    for (int i = 0; i < s.length(); ++i)
    {
        const auto c = s[i];
        const auto note = current.trim();
        const auto minusOfOctave = c == '-' && (note.length() == 1 || note.length() == 2)
                                   && juce::CharacterFunctions::isLetter (note[0])
                                   && (note.length() == 1 || note[1] == '#' || note[1] == 'b' || note[1] == 'B');
        if (c == ' ' || (c == '-' && ! minusOfOctave && current.trim().isNotEmpty()))
        {
            if (current.trim().isNotEmpty())
                parts.add (current.trim());
            current.clear();
        }
        else
            current << c;
    }
    if (current.trim().isNotEmpty())
        parts.add (current.trim());

    if (parts.size() == 1)
        if (const auto n = parseNote (parts[0], middleCIsC3))
            return std::make_pair (*n, *n);
    if (parts.size() == 2)
    {
        const auto a = parseNote (parts[0], middleCIsC3);
        const auto b = parseNote (parts[1], middleCIsC3);
        if (a && b)
            return std::make_pair (std::min (*a, *b), std::max (*a, *b));
    }
    return std::nullopt;
}

std::optional<Extent> extentOf (const engine::Group& g)
{
    if (g.zones.empty())
        return std::nullopt;
    Extent e;
    for (const auto& z : g.zones)
    {
        e.keyLo = std::min (e.keyLo, z.keyLo);
        e.keyHi = std::max (e.keyHi, z.keyHi);
        e.velLo = std::min (e.velLo, z.velLo);
        e.velHi = std::max (e.velHi, z.velHi);
    }
    return e;
}

} // namespace agate::ui::groupsEdit
