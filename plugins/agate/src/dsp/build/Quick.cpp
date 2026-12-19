#include "dsp/build/Quick.h"

#include "dsp/build/Mapping.h"
#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"
#include "formats/Json.h"

#include <algorithm>
#include <cmath>

namespace agate::build
{

namespace
{
    // The stashes live in the Quick settings' preserved members, so every reader keeps them (NOTES.md, Quick).
    const juce::String classicWithin { "classic" }, sliceWithin { "slice" }, zonesKey { "zones" };

    std::vector<engine::Zone> takeStash (engine::QuickSettings& q, const juce::String& within)
    {
        const auto* item = q.unknown.find (within, zonesKey);
        if (item == nullptr)
            return {};

        auto zones = unstashZones (item->json);
        q.unknown.erase (within, zonesKey);
        return zones;
    }

    void putStash (engine::QuickSettings& q, const juce::String& within, const std::vector<engine::Zone>& zones)
    {
        if (zones.empty())
            q.unknown.erase (within, zonesKey);
        else
            q.unknown.set (within, zonesKey, stashZones (zones));
    }

    bool allOnSample (const std::vector<engine::Zone>& zones, const juce::String& sampleId)
    {
        return ! zones.empty() && std::all_of (zones.begin(), zones.end(), [&] (const engine::Zone& z) { return z.sampleId == sampleId; });
    }

    /** Re-draws zone IDs that collide with the group's other zones, and gives each a handle. */
    void adopt (std::vector<engine::Zone>& zones, const engine::Instrument& instrument, juce::Random& random)
    {
        auto taken = engine::idsOf (instrument, engine::IdKind::zone);
        for (auto& z : zones)
        {
            if (z.id.isEmpty() || taken.contains (z.id))
                z.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return taken.contains (id); });
            taken.add (z.id);
            z.handle = engine::newHandle();
        }
    }

    std::int64_t resolvedEnd (const engine::Instrument& instrument, const engine::Zone& z)
    {
        if (z.end != engine::endOfSample)
            return z.end;
        if (const auto* s = instrument.findSample (z.sampleId); s != nullptr && s->info.has_value())
            return s->info->frames;
        return engine::endOfSample;
    }

    std::int64_t fadeFrames (float seconds, double rate, std::int64_t length)
    {
        if (rate <= 0.0)
            return 0;
        return juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, length / 2), (std::int64_t) std::llround (seconds * rate));
    }

    engine::Zone plainZone (const juce::String& sampleId, juce::Random& random, const engine::Instrument& instrument)
    {
        engine::Zone z;
        const auto taken = engine::idsOf (instrument, engine::IdKind::zone);
        z.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return taken.contains (id); });
        z.sampleId = sampleId;
        if (const auto* s = instrument.findSample (sampleId))
            z.name = s->name.upToLastOccurrenceOf (".", false, false);
        z.handle = engine::newHandle();
        return z;
    }

    void ignoreIssues (const engine::ValidationIssue&) {}
} // namespace

std::optional<QuickView> quickView (const engine::Instrument& instrument)
{
    if (instrument.groups.size() != 1)
        return std::nullopt;

    const auto& zones = instrument.groups.front().zones;
    QuickView v;

    if (! zones.empty())
    {
        v.sampleId = zones.front().sampleId;
        if (v.sampleId.isEmpty() || ! allOnSample (zones, v.sampleId))
            return std::nullopt;

        const auto sliced = std::count_if (zones.begin(), zones.end(), [] (const engine::Zone& z) { return z.slice.has_value(); });
        if (sliced == 0 && zones.size() == 1)
        {
            v.zone = 0;
        }
        else if (sliced == (std::ptrdiff_t) zones.size())
        {
            for (size_t i = 0; i < zones.size(); ++i)
                v.slices.push_back (i);
            std::stable_sort (v.slices.begin(), v.slices.end(), [&] (size_t a, size_t b) { return *zones[a].slice < *zones[b].slice; });
        }
        else
        {
            return std::nullopt;
        }
    }

    const auto stored = instrument.quick.has_value() ? instrument.quick->mode : engine::QuickMode::classic;

    if (stored == engine::QuickMode::record)
        v.mode = engine::QuickMode::record;
    else if (! v.slices.empty())
        v.mode = engine::QuickMode::slice;
    else if (v.zone.has_value())
        v.mode = zones[*v.zone].oneShot ? engine::QuickMode::oneShot : engine::QuickMode::classic;
    else
        v.mode = stored;

    return v;
}

engine::QuickSettings& quickSettings (engine::Instrument& instrument)
{
    if (! instrument.quick.has_value())
        instrument.quick.emplace();
    return *instrument.quick;
}

ModeSwitch switchMode (engine::Instrument instrument, engine::QuickMode to, juce::Random& random)
{
    ModeSwitch result;
    const auto view = quickView (instrument);
    if (! view.has_value())
    {
        result.refused = "Quick shows an instrument of one group playing one sound";
        result.instrument = std::move (instrument);
        return result;
    }

    auto& q = quickSettings (instrument);
    auto& group = instrument.groups.front();

    if (to == engine::QuickMode::record)
    {
        q.mode = to;
        result.instrument = std::move (instrument);
        return result;
    }

    if (to == engine::QuickMode::slice)
    {
        if (view->zone.has_value())
        {
            auto kept = takeStash (q, sliceWithin);
            if (! allOnSample (kept, view->sampleId))
            {
                result.needsSlicing = true;
                result.instrument = std::move (instrument);
                return result;
            }

            putStash (q, classicWithin, { group.zones[*view->zone] });
            adopt (kept, instrument, random);
            group.zones = std::move (kept);
        }

        q.mode = to;
        result.instrument = std::move (instrument);
        return result;
    }

    // Classic or One Shot.
    if (! view->slices.empty())
    {
        std::vector<engine::Zone> slices;
        for (auto i : view->slices)
            slices.push_back (group.zones[i]);

        auto kept = takeStash (q, classicWithin);
        if (kept.size() != 1 || kept.front().sampleId != view->sampleId)
        {
            kept.clear();
            kept.push_back (plainZone (view->sampleId, random, instrument));
        }

        putStash (q, sliceWithin, slices);
        group.zones.clear();
        adopt (kept, instrument, random);
        group.zones = std::move (kept);
    }

    if (! group.zones.empty())
        group.zones.front().oneShot = to == engine::QuickMode::oneShot;

    q.mode = to;
    result.instrument = std::move (instrument);
    return result;
}

engine::Instrument openAsInstrument (engine::Instrument instrument)
{
    instrument.ui.view = engine::UiView::map;
    return instrument;
}

//==============================================================================
engine::Instrument setClassic (engine::Instrument instrument, int rootKey, float fineTune, const engine::LoopSettings& loop, juce::Random& random)
{
    const auto view = quickView (instrument);
    if (! view.has_value() || ! view->zone.has_value())
        return instrument;

    auto& z = instrument.groups.front().zones[*view->zone];
    z.rootKey = rootKey;
    z.fineTune = fineTune;
    z.loop = loop;
    z.oneShot = false;
    engine::validate (instrument, ignoreIssues, random);
    return instrument;
}

engine::Instrument setOneShot (engine::Instrument instrument, std::int64_t fadeIn, std::int64_t fadeOut, bool reverse, juce::Random& random)
{
    const auto view = quickView (instrument);
    if (! view.has_value() || ! view->zone.has_value())
        return instrument;

    auto& z = instrument.groups.front().zones[*view->zone];
    z.fadeIn = std::max<std::int64_t> (0, fadeIn);
    z.fadeOut = std::max<std::int64_t> (0, fadeOut);
    z.reverse = reverse;
    z.oneShot = true;
    engine::validate (instrument, ignoreIssues, random);
    return instrument;
}

//==============================================================================
double sampleRateOf (const engine::Instrument& instrument, const juce::String& sampleId)
{
    if (const auto* s = instrument.findSample (sampleId); s != nullptr && s->info.has_value())
        return s->info->rate;
    return 0.0;
}

std::vector<engine::Zone> makeSlices (const juce::String& sampleId, const std::vector<std::int64_t>& markers, std::int64_t end,
                                      double rate, const engine::QuickSettings::Slice& settings, const std::vector<engine::Zone>& templates,
                                      const std::optional<engine::FlexSettings>& flex, juce::Random& random, int* unmapped)
{
    const auto keys = keySequence (settings.startKey, (int) markers.size(), settings.keyMode);
    if (unmapped != nullptr)
        *unmapped = (int) markers.size() - (int) keys.size();

    std::vector<engine::Zone> slices;
    juce::StringArray taken;

    for (size_t i = 0; i < keys.size(); ++i)
    {
        engine::Zone z;
        if (! templates.empty())
        {
            const auto& t = templates[std::min (i, templates.size() - 1)];
            z.levelDb = t.levelDb;
            z.pan = t.pan;
            z.output = t.output;
            z.offsets = t.offsets;
            z.fineTune = t.fineTune;
            z.flex = t.flex;
            if (i < templates.size() && t.slice.has_value())
                z.id = t.id;
        }

        if (z.id.isEmpty() || taken.contains (z.id))
            z.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return taken.contains (id); });
        taken.add (z.id);

        z.name = "Slice " + juce::String ((int) i + 1);
        z.sampleId = sampleId;
        z.rootKey = z.keyLo = z.keyHi = keys[i];
        z.start = markers[i];
        z.end = i + 1 < markers.size() ? markers[i + 1] : end;
        z.anchor = z.start;
        z.fadeIn = fadeFrames (settings.fadeIn, rate, z.end - z.start);
        z.fadeOut = fadeFrames (settings.fadeOut, rate, z.end - z.start);
        z.oneShot = settings.playMode == engine::SlicePlayMode::toEnd;
        z.slice = (int) i;
        if (flex.has_value())
            z.flex = flex;
        z.handle = engine::newHandle();
        slices.push_back (std::move (z));
    }

    return slices;
}

engine::Instrument applySlices (engine::Instrument instrument, const std::vector<std::int64_t>& markers, std::int64_t end, double rate,
                                const engine::QuickSettings::Slice& settings, const std::optional<engine::FlexSettings>& flex,
                                juce::Random& random, int* unmapped)
{
    const auto view = quickView (instrument);
    if (! view.has_value() || view->sampleId.isEmpty() || markers.empty())
        return instrument;

    auto& q = quickSettings (instrument);
    auto& group = instrument.groups.front();

    std::vector<engine::Zone> templates;
    if (view->zone.has_value())
    {
        // Slicing from Classic re-slices the stashed set when it is on this sample, so its slices keep their edits by index.
        if (auto kept = takeStash (q, sliceWithin); allOnSample (kept, view->sampleId))
            templates = std::move (kept);
        else
        {
            templates.push_back (group.zones[*view->zone]);
            templates.back().slice.reset();
        }
        putStash (q, classicWithin, { group.zones[*view->zone] });
    }
    for (auto i : view->slices)
        templates.push_back (group.zones[i]);

    // Other groups' zone IDs never collide here: a Quick instrument has one group.
    group.zones = makeSlices (view->sampleId, markers, end, rate, settings, templates, flex, random, unmapped);
    q.unknown.erase (sliceWithin, zonesKey);
    q.mode = engine::QuickMode::slice;
    q.slice = settings;
    return instrument;
}

std::vector<std::int64_t> sliceMarkers (const engine::Instrument& instrument)
{
    const auto view = quickView (instrument);
    if (! view.has_value() || view->slices.empty())
        return {};

    const auto& zones = instrument.groups.front().zones;
    std::vector<std::int64_t> markers;
    for (auto i : view->slices)
        markers.push_back (zones[i].start);
    markers.push_back (resolvedEnd (instrument, zones[view->slices.back()]));
    return markers;
}

engine::Instrument applySliceSettings (engine::Instrument instrument, const engine::QuickSettings::Slice& settings, juce::Random& random,
                                       int* unmapped)
{
    const auto view = quickView (instrument);
    if (! view.has_value())
        return instrument;

    const auto keys = keySequence (settings.startKey, (int) view->slices.size(), settings.keyMode);
    const auto missing = (int) view->slices.size() - (int) keys.size();
    if (unmapped != nullptr)
        *unmapped = missing;
    if (missing > 0)
        return instrument;

    const auto rate = sampleRateOf (instrument, view->sampleId);
    auto& zones = instrument.groups.front().zones;

    for (size_t n = 0; n < view->slices.size(); ++n)
    {
        auto& z = zones[view->slices[n]];
        z.rootKey = z.keyLo = z.keyHi = keys[n];
        z.oneShot = settings.playMode == engine::SlicePlayMode::toEnd;
        if (rate > 0.0)
        {
            const auto length = resolvedEnd (instrument, z) - z.start;
            z.fadeIn = fadeFrames (settings.fadeIn, rate, length);
            z.fadeOut = fadeFrames (settings.fadeOut, rate, length);
        }
    }

    quickSettings (instrument).slice = settings;
    engine::validate (instrument, ignoreIssues, random);
    return instrument;
}

engine::Instrument setSliceFlex (engine::Instrument instrument, bool enabled, engine::FlexType type, engine::FlexMode mode, float speed,
                                 std::optional<double> tempo)
{
    const auto view = quickView (instrument);
    if (! view.has_value())
        return instrument;

    for (auto i : view->slices)
    {
        auto& z = instrument.groups.front().zones[i];
        auto f = z.flex.value_or (engine::FlexSettings {});
        f.enabled = enabled;
        f.type = type;
        f.mode = mode;
        f.speed = speed;
        if (tempo.has_value())
            f.tempo = *tempo;
        z.flex = f;
    }
    return instrument;
}

//==============================================================================
juce::String stashZones (const std::vector<engine::Zone>& zones)
{
    engine::Instrument carrier;
    engine::Group g;
    g.id = "g00000000";
    g.zones = zones;
    carrier.groups.push_back (std::move (g));

    const auto text = formats::writeDocumentUtf8 (carrier);
    formats::json::Reader reader (text.data(), text.size());

    juce::String key;
    if (! reader.enterObject())
        return "[]";

    while (reader.nextMember (key))
    {
        if (key != "groups")
        {
            reader.skip();
            continue;
        }

        if (! reader.enterArray() || ! reader.nextItem() || ! reader.enterObject())
            return "[]";

        while (reader.nextMember (key))
        {
            if (key != "zones")
            {
                reader.skip();
                continue;
            }

            std::string compact;
            return reader.capture (compact) ? juce::String::fromUTF8 (compact.data(), (int) compact.size()) : juce::String ("[]");
        }
        return "[]";
    }
    return "[]";
}

std::vector<engine::Zone> unstashZones (const juce::String& json)
{
    const auto text = R"({"format":"agate","version":1,"minReaderVersion":1,"groups":[{"id":"g00000000","zones":)" + json + "}]}";
    auto read = formats::readDocument (text);
    if (read.result.failed() || read.instrument.groups.empty())
        return {};
    return std::move (read.instrument.groups.front().zones);
}

} // namespace agate::build
