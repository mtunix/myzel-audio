#pragma once

#include "dsp/engine/InstrumentModel.h"
#include "formats/Json.h"

#include <algorithm>
#include <random>
#include <string>

// A seeded generator of instruments for Gate 10's round trip (src/formats/NOTES.md, Gates): every
// schema field takes random values inside its range, the relations validate() repairs already hold,
// and unknown properties are added wherever the writer emits the object that holds them. Equal seeds
// give equal instruments.

namespace agate::formats::testing
{

class DocumentGenerator
{
public:
    explicit DocumentGenerator (std::uint64_t seed) : rng (seed) {}

    engine::Instrument instrument()
    {
        using namespace engine;
        Instrument i;

        meta (i.meta);
        i.embedSamplesInSession = coin();
        globals (i.globals);
        voice (i.voice);

        const auto numSamples = integer (0, 6);
        for (int s = 0; s < numSamples; ++s)
            i.samples.push_back (sample (i));

        const auto numGroups = integer (0, 4);
        for (int g = 0; g < numGroups; ++g)
            i.groups.push_back (group (i));

        const auto numSlots = integer (0, numMatrixSlots);
        for (int m = 0; m < numSlots; ++m)
            i.matrix.push_back (slot (i));

        for (auto& name : i.macroNames)
            if (chance (0.5))
                name = text();

        if (coin())
        {
            i.quick.emplace();
            quick (*i.quick);
        }

        ui (i.ui, i);

        unknownsIn (i.unknown, { "", "settings", "globals", "macros.0", "macros.5" });
        if (chance (0.3))
            for (int n = integer (1, 3); n > 0; --n)
                i.extensions.set ({}, juce::String::fromUTF8 (textUtf8().c_str()), juce::String::fromUTF8 (value (2).c_str()));

        return i;
    }

private:
    std::mt19937_64 rng;

    int integer (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); }
    std::int64_t integer64 (std::int64_t lo, std::int64_t hi) { return std::uniform_int_distribution<std::int64_t> (lo, hi) (rng); }
    bool coin() { return integer (0, 1) == 1; }
    bool chance (double p) { return std::uniform_real_distribution<double> (0.0, 1.0) (rng) < p; }

    /** A float in [lo, hi]: often a round value, else any float in the range, the bounds included now and then. */
    float real (float lo, float hi)
    {
        switch (integer (0, 5))
        {
            case 0: return lo;
            case 1: return hi;
            case 2: return std::clamp (std::round (std::uniform_real_distribution<float> (lo, hi) (rng)), lo, hi);
            default: return std::uniform_real_distribution<float> (lo, hi) (rng);
        }
    }

    double real64 (double lo, double hi)
    {
        return coin() ? std::round (std::uniform_real_distribution<double> (lo, hi) (rng))
                      : std::uniform_real_distribution<double> (lo, hi) (rng);
    }

    template <typename E>
    E pick (int count) { return (E) integer (0, count - 1); }

    std::string textUtf8()
    {
        static const char* const pieces[] { "a", "Z", "7", " ", "-", "_", "\"", "\\", "/", "\n", "\t", "\x01", "\x1f",
                                            "\xc3\xa9", "\xc3\x9f", "\xe2\x80\x94", "\xe2\x88\x92", "\xe6\xa5\xbd",
                                            "\xf0\x9f\x8e\xb9", "\xf0\x9f\x98\x80", "{", "}", "[", ":", ",", "0" };
        std::string s;
        for (int n = integer (0, 12); n > 0; --n)
            s += pieces[integer (0, (int) std::size (pieces) - 1)];
        return s;
    }

    juce::String text() { const auto s = textUtf8(); return juce::String::fromUTF8 (s.data(), (int) s.size()); }

    juce::String id (engine::IdKind kind, const juce::StringArray& taken)
    {
        for (;;)
        {
            juce::String candidate;
            if (chance (0.8))
            {
                candidate = juce::String::charToString ((juce::juce_wchar) engine::idPrefix (kind))
                          + juce::String::toHexString ((juce::int64) (std::uint32_t) rng()).paddedLeft ('0', 8);
            }
            else
            {
                candidate = text();     // readers accept any non-empty string
            }

            if (candidate.isNotEmpty() && ! taken.contains (candidate))
                return candidate;
        }
    }

    /** Compact JSON as the reader captures it: numbers as written, strings escaped canonically. */
    std::string value (int depth)
    {
        switch (integer (0, depth > 0 ? 7 : 4))
        {
            case 0: return "null";
            case 1: return coin() ? "true" : "false";
            case 2: return std::to_string (integer (-100000, 100000));
            case 3: return coin() ? "0.5" : "-1.25e+3";
            case 4: return json::quote (textUtf8());
            case 5:
            case 6:
            {
                std::string a = "[";
                for (int n = integer (0, 3); n > 0; --n)
                    a += (a.size() > 1 ? "," : "") + value (depth - 1);
                return a + "]";
            }
            default:
            {
                std::string o = "{";
                for (int n = integer (0, 3); n > 0; --n)
                    o += (o.size() > 1 ? "," : "") + json::quote ("k" + std::to_string (n)) + ":" + value (depth - 1);
                return o + "}";
            }
        }
    }

    engine::Fingerprint fingerprint()
    {
        if (chance (0.2))
            return {};
        return { integer64 (0, (std::int64_t) 1 << 40), rng() };
    }

    void meta (engine::Meta& m)
    {
        m.name = text();
        m.author = text();
        m.description = text();
        m.category = text();
        for (int n = integer (0, 4); n > 0; --n)
            m.keywords.push_back (text());

        if (coin())
            m.licence = engine::Licence { text(), text(), text() };

        m.generatorName = text();
        m.generatorVersion = text();

        if (coin())
            m.importedFrom = engine::ImportedFrom { text(), text(), text(), fingerprint() };

        std::vector<const char*> w { "", "generator" };
        if (m.licence) w.push_back ("licence");
        if (m.importedFrom) w.push_back ("importedFrom");
        if (m.importedFrom && m.importedFrom->fingerprint.known()) w.push_back ("importedFrom.fingerprint");
        unknownsIn (m.unknown, w);
    }

    /** Unknown keys never collide with a known one: they start with "x-". */
    void unknownsIn (engine::UnknownProperties& bag, const std::vector<const char*>& w)
    {
        if (! chance (0.25))
            return;

        for (int n = integer (1, 3); n > 0; --n)
        {
            const auto key = "x-" + textUtf8() + std::to_string (n);
            bag.set (w[(size_t) integer (0, (int) w.size() - 1)], juce::String::fromUTF8 (key.data(), (int) key.size()),
                     juce::String::fromUTF8 (value (3).c_str()));
        }
    }

    void globals (engine::Globals& g)
    {
        g.volume = real (-60.0f, 12.0f);
        g.pan = real (-100.0f, 100.0f);
        g.tune = real (-24.0f, 24.0f);
        g.glide = real (0.0f, 5000.0f);
        g.polyMode = pick<engine::VoiceMode> (3);
        for (auto& m : g.macros)
            m = real (0.0f, 100.0f);
        for (auto& c : g.filterCutoff)
            c = real (20.0f, 20000.0f);
        for (auto& r : g.filterResonance)
            r = real (0.0f, 100.0f);
        g.ampAttack = real (0.0f, 20000.0f);
        g.ampDecay = real (0.0f, 20000.0f);
        g.ampSustain = real (0.0f, 100.0f);
        g.ampRelease = real (0.0f, 20000.0f);
    }

    engine::Breakpoints points (float xLo, float xHi, float yLo, float yHi)
    {
        engine::Breakpoints p;
        for (int n = integer (1, 6); n > 0; --n)
            p.emplace_back (real (xLo, xHi), real (yLo, yHi));
        std::stable_sort (p.begin(), p.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        return p;
    }

    void envelope (engine::EnvelopeSettings& e, bool amp)
    {
        e.delay = real (0.0f, 10.0f);
        e.hold = real (0.0f, 10.0f);
        if (! amp)
        {
            e.attack = real (0.0f, 20.0f);
            e.decay = real (0.0f, 20.0f);
            e.sustain = real (0.0f, 1.0f);
            e.release = real (0.0f, 20.0f);
        }
        e.attackCurve = real (-1.0f, 1.0f);
        e.decayCurve = real (-1.0f, 1.0f);
        e.releaseCurve = real (-1.0f, 1.0f);
        e.velocity = real (0.0f, 1.0f);
    }

    engine::NoteValue noteValue() { return { pick<engine::SyncDivision> (10), pick<engine::SyncFeel> (3) }; }

    void voice (engine::VoiceSettings& v)
    {
        using namespace engine;

        for (auto& f : v.filters)
        {
            f.mode = pick<FilterMode> (7);
            f.slope24 = coin();
            f.keyTrack = real (0.0f, 2.0f);
            f.keyCenter = integer (0, 127);
        }

        v.routing = pick<FilterRouting> (2);
        v.blend = real (0.0f, 1.0f);
        v.drive = real (0.0f, 1.0f);

        for (size_t e = 0; e < v.env.size(); ++e)
            envelope (v.env[e], e == 0);

        for (auto& l : v.lfo)
        {
            l.shape = pick<LfoShape> (7);
            l.rateHz = real (0.01f, 100.0f);
            l.sync = coin();
            l.syncRate = noteValue();
            l.poly = coin();
            l.delay = real (0.0f, 10.0f);
            l.fade = real (0.0f, 10.0f);
            l.phase = real (0.0f, 1.0f);
            l.randomPhase = coin();
        }

        if (coin())
            v.velocityCurve.preset = pick<VelocityPreset> (3);
        else
            v.velocityCurve.points = points (1.0f, 127.0f, 0.0f, 1.0f);

        v.polyphony = integer (1, maxPolyphony);
        v.flexPolyphony = integer (1, 64);
        v.glideMode = pick<GlideMode> (2);
        v.bendUp = integer (0, 96);
        v.bendDown = integer (0, 96);
        v.mpe = pick<MpeMode> (4);
        v.mpeBend = integer (0, 96);
        v.articulationCc = integer (-1, 127);
        v.volumeCcs = coin();
        v.seed = (std::uint32_t) integer64 (1, UINT32_MAX);

        if (coin())
        {
            KeySwitchRange k;
            k.lo = integer (0, 127);
            k.hi = integer (k.lo, 127);
            k.defaultKey = integer (k.lo, k.hi);
            if (coin())
                k.latched = integer (k.lo, k.hi);
            v.keySwitch = k;
        }

        std::vector<const char*> w { "", "mpe", "filters", "filters.filter1", "filters.filter2", "envelopes", "envelopes.env1",
                                     "envelopes.env3", "lfos", "lfos.lfo2", "velocityCurve" };
        if (v.keySwitch) w.push_back ("keySwitch");
        unknownsIn (v.unknown, w);
    }

    engine::SampleRef sample (const engine::Instrument& i)
    {
        using namespace engine;
        SampleRef s;
        s.id = id (IdKind::sample, idsOf (i, IdKind::sample));
        s.name = text();
        s.path = text();
        s.absolutePath = text();
        s.fingerprint = fingerprint();

        switch (integer (0, 2))
        {
            case 1:
                s.container.type = SampleContainer::Type::zip;
                s.container.entry = text();
                break;
            case 2:
                s.container.type = SampleContainer::Type::sf2;
                s.container.index = integer (-1, 65535);
                s.container.pair = integer (-1, 65535);
                s.container.sampleName = text();
                break;
            default:
                break;
        }

        if (coin())
            s.info = SampleInfo { integer64 (0, (std::int64_t) 1 << 40), coin() ? 48000.0 : real64 (0.0, 1.0e7), integer (0, 1024),
                                  integer (0, 64), text() };

        std::vector<const char*> w { "" };
        if (s.fingerprint.known()) w.push_back ("fingerprint");
        if (s.container.type != SampleContainer::Type::none) w.push_back ("container");
        if (s.info) w.push_back ("info");
        unknownsIn (s.unknown, w);
        return s;
    }

    void offsets (engine::Offsets& o)
    {
        if (chance (0.5))
            return;

        for (size_t f = 0; f < 2; ++f)
        {
            if (coin()) o.cutoff[f] = real (-120.0f, 120.0f);
            if (coin()) o.resonance[f] = real (-1.0f, 1.0f);
        }
        if (coin()) o.drive = real (-1.0f, 1.0f);
        for (size_t e = 0; e < 3; ++e)
        {
            for (auto& t : o.envTime[e])
                if (chance (0.3))
                    t = real (-20.0f, 20.0f);
            if (chance (0.3))
                o.envSustain[e] = real (-1.0f, 1.0f);
        }
    }

    engine::Group group (const engine::Instrument& i)
    {
        using namespace engine;
        Group g;
        g.id = id (IdKind::group, idsOf (i, IdKind::group));
        g.name = text();
        g.tint = integer (0, 255);
        g.levelDb = real (silenceDb, 12.0f);
        g.pan = real (-1.0f, 1.0f);
        g.output = integer (0, numOutputBuses - 1);
        g.mute = coin();
        g.solo = coin();
        g.crossfadeCurve = pick<CrossfadeCurve> (3);
        g.crossfadeSource = pick<CrossfadeSource> (3);
        g.crossfadeNumber = g.crossfadeSource == CrossfadeSource::cc ? integer (0, 127)
                          : g.crossfadeSource == CrossfadeSource::macro ? integer (1, numMacros) : 0;

        auto& r = g.rules;
        if (coin()) { KeySwitchRule k; k.lo = integer (0, 127); k.hi = integer (k.lo, 127); k.mode = pick<KeySwitchMode> (4); r.keySwitch = k; }
        for (int n = integer (0, maxCcRules); n > 0; --n) { CcRule c; c.cc = integer (0, 127); c.lo = integer (0, 127); c.hi = integer (c.lo, 127); r.cc.push_back (c); }
        if (coin()) { IntRange a; a.lo = integer (0, 127); a.hi = integer (a.lo, 127); r.articulation = a; }
        if (coin()) { IntRange a; a.lo = integer (1, 16); a.hi = integer (a.lo, 16); r.channel = a; }
        if (coin()) { const auto a = real (-1.0f, 1.0f), b = real (-1.0f, 1.0f); r.bend = FloatRange { std::min (a, b), std::max (a, b) }; }
        if (coin()) { const auto a = real (0.0f, 999.0f), b = real (0.0f, 999.0f); r.tempo = FloatRange { std::min (a, b), std::max (a, b) }; }
        if (coin()) { RoundRobinRule rr; rr.chain = text(); rr.length = integer (1, maxRoundRobinLength); rr.position = integer (1, rr.length); rr.mode = pick<RoundRobinMode> (2); r.roundRobin = rr; }
        r.trigger = pick<Trigger> (4);
        r.releaseIgnoresSustain = coin();
        r.releaseDecay = coin() ? 0.0f : real (0.0f, 96.0f);
        r.releaseVelocity = pick<ReleaseVelocity> (2);

        g.voiceLimit = integer (0, maxPolyphony);
        g.notePolyphony = integer (0, 16);
        g.noteSelfMask = coin();
        g.choke.chokeClass = integer (0, maxChokeClasses);
        g.choke.chokedBy = coin() ? 0u : (std::uint32_t) rng();
        g.choke.fadeIsRelease = chance (0.3);
        if (! g.choke.fadeIsRelease)
            g.choke.fade = real (0.002f, 0.5f);
        offsets (g.offsets);

        const auto numZones = integer (0, 12);
        for (int n = 0; n < numZones; ++n)
            g.zones.push_back (zone (i, g));

        std::vector<const char*> w { "", "xfadeSource", "rules", "choke", "offsets", "offsets.env2", "offsets.filter1" };
        if (r.keySwitch) w.push_back ("rules.keySwitch");
        if (! r.cc.empty()) w.push_back ("rules.cc.0");
        if (r.articulation) w.push_back ("rules.articulation");
        if (r.roundRobin) w.push_back ("rules.roundRobin");
        unknownsIn (g.unknown, w);
        return g;
    }

    engine::Zone zone (const engine::Instrument& i, const engine::Group& owner)
    {
        using namespace engine;
        Zone z;

        auto taken = idsOf (i, IdKind::zone);
        for (const auto& other : owner.zones)
            taken.add (other.id);
        z.id = id (IdKind::zone, taken);
        z.name = text();
        if (! i.samples.empty() && chance (0.9))
            z.sampleId = i.samples[(size_t) integer (0, (int) i.samples.size() - 1)].id;

        z.keyLo = integer (0, 127);
        z.keyHi = integer (z.keyLo, 127);
        z.rootKey = integer (0, 127);
        z.velLo = integer (1, 127);
        z.velHi = integer (z.velLo, 127);
        z.fineTune = real (-100.0f, 100.0f);
        z.pitchTracking = real (0.0f, 2.0f);
        z.levelDb = real (silenceDb, 24.0f);
        z.pan = real (-1.0f, 1.0f);
        z.keyScaleDbPerOct = real (-12.0f, 12.0f);
        if (coin())
        {
            z.keyFadeIn = integer (0, 127);
            z.keyFadeOut = integer (0, 127);
            z.velFadeIn = integer (0, 127);
            z.velFadeOut = integer (0, 127);
        }
        z.reverse = coin();
        z.oneShot = coin();

        z.start = coin() ? 0 : integer64 (0, 1 << 24);
        z.end = coin() ? endOfSample : z.start + integer64 (1, 1 << 24);
        const auto length = z.end == endOfSample ? (std::int64_t) 1 << 30 : z.end - z.start;
        z.fadeIn = integer64 (0, length);
        z.fadeOut = integer64 (0, length);
        z.anchor = z.start + integer64 (0, length - 1);

        auto& l = z.loop;
        l.mode = pick<LoopMode> (4);
        l.start = z.start + integer64 (0, length - 1);
        const auto last = z.start + length - 1;
        l.end = coin() ? endOfSample : integer64 (l.start + 1, last + 1);
        const auto loopEnd = l.end != endOfSample ? l.end : (z.end != endOfSample ? z.end : maxFrame);
        l.crossfade = integer64 (0, std::min (loopEnd - l.start, l.start - z.start));
        l.crossfadeShape = pick<LoopCrossfadeShape> (3);
        l.crossfadeR = real (-0.5f, 1.0f);
        l.playToEndOnRelease = coin();

        z.output = integer (-1, numOutputBuses - 1);
        if (coin())
        {
            z.rrLength = integer (1, maxRoundRobinLength);
            z.rrPosition = integer (1, z.rrLength);
        }
        if (coin())
        {
            const auto a = real (0.0f, 1.0f), b = real (0.0f, 1.0f);
            if (a < b) { z.randomLo = a; z.randomHi = b; }
        }
        offsets (z.offsets);

        if (coin())
        {
            FlexSettings f;
            f.enabled = coin();
            f.type = pick<FlexType> (2);
            f.mode = pick<FlexMode> (2);
            f.speed = real (0.25f, 4.0f);
            f.tempo = real64 (1.0, 999.0);
            f.tempoSource = pick<TempoSource> (4);
            f.beats = real64 (0.0, 4096.0);
            if (! i.samples.empty() && coin())
                f.renderedSampleId = i.samples.front().id;
            unknownsIn (f.unknown, { "" });
            z.flex = f;
        }

        if (coin())
            z.slice = integer (0, 4095);

        std::vector<const char*> w { "", "key", "velocity", "xfade", "xfade.key", "loop", "roundRobin", "random", "offsets", "offsets.env1" };
        if (z.slice) w.push_back ("slice");
        unknownsIn (z.unknown, w);
        return z;
    }

    int sourceNumber (engine::ModSource s)
    {
        return s == engine::ModSource::cc ? integer (0, 127) : s == engine::ModSource::macro ? integer (1, engine::numMacros) : 0;
    }

    engine::MatrixSlot slot (const engine::Instrument& i)
    {
        using namespace engine;
        MatrixSlot m;
        m.id = id (IdKind::slot, idsOf (i, IdKind::slot));
        m.bypass = coin();
        if (! i.groups.empty() && coin())
            m.scopeGroupId = i.groups[(size_t) integer (0, (int) i.groups.size() - 1)].id;

        m.source.source = pick<ModSource> (numModSources);
        m.source.number = sourceNumber (m.source.source);
        m.source.invert = coin();
        if (m.source.source != ModSource::none && coin())
            m.source.points = infoOf (m.source.source).bipolar ? points (-1.0f, 1.0f, -1.0f, 1.0f) : points (0.0f, 127.0f, -1.0f, 1.0f);
        else
            m.source.curve = pick<CurvePreset> (4);

        if (coin())
        {
            m.via.source = (ModSource) integer (1, numModSources - 1);
            m.via.number = sourceNumber (m.via.source);
            m.via.invert = coin();
        }

        m.target = pick<ModTarget> (numModTargets);
        const auto limit = infoOf (m.target).amountLimit;
        m.amount = real (-limit, limit);
        m.amountAtViaMin = real (-limit, limit);

        std::vector<const char*> w { "", "source", "source.curve", "target", "via" };
        if (m.scopeGroupId.isNotEmpty()) w.push_back ("scope");
        unknownsIn (m.unknown, w);
        return m;
    }

    void quick (engine::QuickSettings& q)
    {
        using namespace engine;
        q.mode = pick<QuickMode> (4);
        q.slice.method = pick<SliceMethod> (4);
        q.slice.sensitivity = real (0.0f, 1.0f);
        q.slice.divisions = integer (1, 256);
        q.slice.beatDivision = noteValue();
        q.slice.startKey = integer (0, 127);
        q.slice.keyMode = pick<SliceKeyMode> (3);
        q.slice.playMode = pick<SlicePlayMode> (2);
        q.slice.fadeIn = real (0.0f, 1.0f);
        q.slice.fadeOut = real (0.0f, 1.0f);
        q.record.start = pick<RecordStart> (2);
        q.record.thresholdDb = real (-96.0f, 0.0f);
        q.record.maxSeconds = real (1.0f, 600.0f);
        unknownsIn (q.unknown, { "", "classic", "oneShot", "slice", "record" });
    }

    void ui (engine::InstrumentUi& u, const engine::Instrument& i)
    {
        using namespace engine;
        u.view = pick<UiView> (4);
        u.scope = pick<UiScope> (3);
        if (u.scope != UiScope::instrument || coin())
            u.scopeId = text();
        for (const auto& g : i.groups)
            if (coin())
                u.selectedGroups.push_back (g.id);
        for (int n = integer (0, 3); n > 0; --n)
            u.selectedZones.push_back (text());
        u.mapKeyLo = integer (0, 127);
        u.mapKeyHi = integer (u.mapKeyLo, 127);
        u.mapVelocityZoom = real (0.25f, 16.0f);
        if (coin())
            u.waveZoneId = text();
        u.waveStart = integer64 (0, 1 << 30);
        u.waveEnd = integer64 (u.waveStart, (std::int64_t) 1 << 31);
        if (coin())
            u.modSlotId = text();
        u.sidebar = pick<SidebarMode> (2);
        u.sidebarOpen = coin();
        unknownsIn (u.unknown, { "", "scope", "selection", "map", "wave", "mod", "sidebar" });
    }
};

/** Sorts every bag by (within, key): the reader rebuilds a bag in document order, not in insertion order. */
inline void sortBags (engine::Instrument& i)
{
    auto sort = [] (engine::UnknownProperties& bag)
    {
        std::stable_sort (bag.items.begin(), bag.items.end(), [] (const auto& a, const auto& b)
                          { return a.within != b.within ? a.within < b.within : a.key < b.key; });
    };

    sort (i.unknown);
    sort (i.extensions);
    sort (i.meta.unknown);
    sort (i.voice.unknown);
    for (auto& s : i.samples) sort (s.unknown);
    for (auto& g : i.groups)
    {
        sort (g.unknown);
        for (auto& z : g.zones)
        {
            sort (z.unknown);
            if (z.flex) sort (z.flex->unknown);
        }
    }
    for (auto& m : i.matrix) sort (m.unknown);
    if (i.quick) sort (i.quick->unknown);
    sort (i.ui.unknown);
}

} // namespace agate::formats::testing
