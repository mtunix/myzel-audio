#include "formats/AgateDocument.h"

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/Json.h"

#include <algorithm>
#include <climits>
#include <map>

namespace agate::formats
{

namespace
{
    using namespace engine;
    using json::Node;
    using json::Type;
    using Severity = ReportItem::Severity;

    // The frozen spellings (NOTES.md, Frozen strings), each in its enumeration's order.
    template <size_t N>
    using Names = std::array<std::string_view, N>;

    constexpr Names<3> voiceModeNames { "poly", "mono", "legato" };
    constexpr Names<2> glideModeNames { "time", "rate" };
    constexpr Names<4> mpeModeNames { "off", "lower", "upper", "both" };
    constexpr Names<7> filterTypeNames { "off", "lowpass", "bandpass", "highpass", "notch", "peak", "ladder" };
    constexpr Names<2> routingNames { "serial", "parallel" };
    constexpr Names<7> waveNames { "sine", "triangle", "sawUp", "sawDown", "square", "sampleHold", "smoothRandom" };
    constexpr Names<2> lfoModeNames { "poly", "mono" };
    constexpr Names<3> velocityPresetNames { "square", "linear", "sf2Concave" };
    constexpr Names<3> crossfadeCurveNames { "linearDb", "linearGain", "equalPower" };
    constexpr Names<3> crossfadeSourceNames { "velocity", "cc", "macro" };
    constexpr Names<4> keySwitchModeNames { "last", "down", "up", "previous" };
    constexpr Names<2> roundRobinModeNames { "cycle", "random" };
    constexpr Names<2> releaseVelocityNames { "noteOn", "release" };
    constexpr Names<4> triggerNames { "attack", "release", "first", "legato" };
    constexpr Names<4> loopModeNames { "off", "forward", "reverse", "alternate" };
    constexpr Names<3> loopShapeNames { "equalGain", "equalPower", "correlated" };
    constexpr Names<2> flexTypeNames { "rhythmic", "tonal" };
    constexpr Names<2> flexModeNames { "keepSpeed", "followTempo" };
    constexpr Names<4> tempoSourceNames { "acid", "grid", "loopLength", "manual" };
    constexpr Names<4> curvePresetNames { "linear", "slowStart", "fastStart", "switch" };
    constexpr Names<4> quickModeNames { "classic", "oneShot", "slice", "record" };
    constexpr Names<4> sliceMethodNames { "transient", "beat", "equal", "manual" };
    constexpr Names<3> sliceKeyModeNames { "chromatic", "white", "black" };
    constexpr Names<2> slicePlayModeNames { "gate", "toEnd" };
    constexpr Names<2> recordStartNames { "now", "threshold" };
    constexpr Names<4> viewNames { "quick", "map", "wave", "mod" };
    constexpr Names<3> scopeKindNames { "instrument", "group", "zone" };
    constexpr Names<2> sidebarModeNames { "groups", "browser" };
    constexpr Names<3> containerTypeNames { "none", "zip", "sf2" };
    constexpr Names<10> divisionNames { "8/1", "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };

    constexpr Names<3> envNames { "env1", "env2", "env3" };
    constexpr Names<4> lfoNames { "lfo1", "lfo2", "lfo3", "lfo4" };
    constexpr Names<2> filterNames { "filter1", "filter2" };
    constexpr Names<5> envTimeNames { "delay", "attack", "hold", "decay", "release" };

    // The host parameters' order (../plugin/NOTES.md, Parameters), Quality left out.
    constexpr Names<21> globalNames { "volume", "pan", "tune", "glide", "polyMode",
                                      "macro1", "macro2", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8",
                                      "filter1Cutoff", "filter1Resonance", "filter2Cutoff", "filter2Resonance",
                                      "ampAttack", "ampDecay", "ampSustain", "ampRelease" };

    constexpr size_t polyModeGlobal = 4;

    float* globalField (Globals& g, size_t index) noexcept
    {
        switch (index)
        {
            case 0: return &g.volume;
            case 1: return &g.pan;
            case 2: return &g.tune;
            case 3: return &g.glide;
            case 13: return &g.filterCutoff[0];
            case 14: return &g.filterResonance[0];
            case 15: return &g.filterCutoff[1];
            case 16: return &g.filterResonance[1];
            case 17: return &g.ampAttack;
            case 18: return &g.ampDecay;
            case 19: return &g.ampSustain;
            case 20: return &g.ampRelease;
            default: break;
        }

        if (index >= 5 && index < 5 + (size_t) numMacros)
            return &g.macros[index - 5];

        return nullptr;
    }

    template <size_t N>
    std::optional<int> lookup (std::string_view s, const Names<N>& names) noexcept
    {
        for (size_t i = 0; i < N; ++i)
            if (names[i] == s)
                return (int) i;
        return std::nullopt;
    }

    std::optional<int> lookupSource (std::string_view s) noexcept
    {
        for (const auto& info : modSources)
            if (info.id == s)
                return (int) info.source;
        return std::nullopt;
    }

    std::optional<int> lookupTarget (std::string_view s) noexcept
    {
        for (const auto& info : modTargets)
            if (info.id == s)
                return (int) info.target;
        return std::nullopt;
    }

    std::string noteValueText (NoteValue v)
    {
        std::string s (divisionNames[(size_t) v.division]);
        if (v.feel == SyncFeel::dotted)
            s += 'D';
        else if (v.feel == SyncFeel::triplet)
            s += 'T';
        return s;
    }

    std::optional<NoteValue> parseNoteValue (std::string_view s) noexcept
    {
        auto feel = SyncFeel::straight;

        if (! s.empty() && (s.back() == 'D' || s.back() == 'T'))
        {
            feel = s.back() == 'D' ? SyncFeel::dotted : SyncFeel::triplet;
            s.remove_suffix (1);
        }

        if (const auto d = lookup (s, divisionNames))
            return NoteValue { (SyncDivision) *d, feel };

        return std::nullopt;
    }

    juce::String fromUtf8 (const std::string& s)
    {
        return juce::String::fromUTF8 (s.data(), (int) s.size());
    }

    juce::String join (const juce::String& within, const juce::String& key)
    {
        return within.isEmpty() ? key : within + "." + key;
    }

    juce::String keyString (std::string_view key)
    {
        return juce::String::fromUTF8 (key.data(), (int) key.size());
    }

    bool hasEntriesWithin (const UnknownProperties& bag, const juce::String& within)
    {
        const auto prefix = within + ".";
        for (const auto& p : bag.items)
            if (p.within == within || p.within.startsWith (prefix))
                return true;
        return false;
    }

    //==============================================================================
    /** One object being written: its known members in the schema's order, then the unknown ones it read. */
    class ObjectOut
    {
    public:
        ObjectOut (const UnknownProperties& b, juce::String w) : bag (b), within (std::move (w)) {}

        /** A known member; a value kept from the document (wrong type, unknown name) stands in for it, even when `present` is false. */
        void add (std::string_view key, Node value, bool present = true)
        {
            keys.push_back (key);

            if (! bag.isEmpty())
                if (const auto* kept = bag.find (within, keyString (key)))
                {
                    node.add (key, keptNode (kept->json));
                    return;
                }

            if (present)
                node.add (key, std::move (value));
        }

        /** Whether a nested object has anything to write besides its defaults. */
        bool keeps (std::string_view key) const { return ! bag.isEmpty() && hasEntriesWithin (bag, join (within, keyString (key))); }

        juce::String childWithin (std::string_view key) const { return join (within, keyString (key)); }

        Node finish()
        {
            for (const auto& p : bag.items)
            {
                if (p.within != within)
                    continue;

                const auto key = p.key.toStdString();
                if (std::find (keys.begin(), keys.end(), std::string_view (key)) == keys.end())
                    node.add (key, keptNode (p.json));
            }

            return std::move (node);
        }

        static Node keptNode (const juce::String& compact)
        {
            const auto text = compact.toStdString();
            if (auto parsed = json::parse (text))
                return std::move (*parsed);
            return Node::null();
        }

    private:
        const UnknownProperties& bag;
        juce::String within;
        Node node = Node::object();
        std::vector<std::string_view> keys;
    };

    template <size_t N, typename E>
    Node nameNode (E value, const Names<N>& names)
    {
        return Node::string (names[(size_t) value]);
    }

    Node stringOrNull (const juce::String& s)
    {
        return s.isEmpty() ? Node::null() : Node::string (s);
    }

    Node frameOrNull (std::int64_t frame)
    {
        return frame == endOfSample ? Node::null() : Node::integer (frame);
    }

    Node breakpoints (const Breakpoints& points)
    {
        auto array = Node::array();
        for (const auto& [x, y] : points)
        {
            auto pair = Node::array();
            pair.push (Node::number (x));
            pair.push (Node::number (y));
            array.push (std::move (pair));
        }
        return array;
    }

    Node fingerprintNode (const Fingerprint& f, const UnknownProperties& bag, const juce::String& within)
    {
        if (! f.known() && ! hasEntriesWithin (bag, within))
            return Node::null();

        ObjectOut o (bag, within);
        o.add ("size", Node::integer (f.size));
        o.add ("xxh64", Node::string (toHex (f.xxh64)));
        return o.finish();
    }

    //==============================================================================
    class DocumentWriter
    {
    public:
        explicit DocumentWriter (const Instrument& i) : instrument (i) {}

        Node write()
        {
            ObjectOut o (instrument.unknown, {});
            o.add ("format", Node::string ("agate"));
            o.add ("version", Node::integer (documentVersion));
            o.add ("minReaderVersion", Node::integer (minReaderVersion));
            o.add ("meta", meta (instrument.meta));
            o.add ("settings", settings());
            o.add ("globals", globals());
            o.add ("voice", voice (instrument.voice));

            auto samples = Node::array();
            for (const auto& s : instrument.samples)
                samples.push (sample (s));
            o.add ("samples", std::move (samples));

            auto groups = Node::array();
            for (const auto& g : instrument.groups)
                groups.push (group (g));
            o.add ("groups", std::move (groups));

            auto matrix = Node::array();
            for (const auto& m : instrument.matrix)
                matrix.push (slot (m));
            o.add ("matrix", std::move (matrix));

            o.add ("macros", macros());
            o.add ("quick", instrument.quick.has_value() ? quick (*instrument.quick) : Node::null());
            o.add ("ui", ui (instrument.ui));

            ObjectOut extensions (instrument.extensions, {});
            o.add ("extensions", extensions.finish());
            return o.finish();
        }

    private:
        const Instrument& instrument;

        static Node meta (const Meta& m)
        {
            ObjectOut o (m.unknown, {});
            o.add ("name", Node::string (m.name));
            o.add ("author", Node::string (m.author));
            o.add ("description", Node::string (m.description));
            o.add ("category", Node::string (m.category));

            auto keywords = Node::array();
            for (const auto& k : m.keywords)
                keywords.push (Node::string (k));
            o.add ("keywords", std::move (keywords));

            if (m.licence.has_value())
            {
                ObjectOut l (m.unknown, "licence");
                l.add ("spdx", Node::string (m.licence->spdx));
                l.add ("attribution", Node::string (m.licence->attribution));
                l.add ("url", Node::string (m.licence->url));
                o.add ("licence", l.finish());
            }
            else
            {
                o.add ("licence", Node::null());
            }

            ObjectOut generator (m.unknown, "generator");
            generator.add ("name", Node::string (m.generatorName));
            generator.add ("version", Node::string (m.generatorVersion));
            o.add ("generator", generator.finish());

            if (m.importedFrom.has_value())
            {
                const auto& f = *m.importedFrom;
                ObjectOut i (m.unknown, "importedFrom");
                i.add ("format", Node::string (f.format));
                i.add ("path", Node::string (f.path));
                i.add ("fingerprint", fingerprintNode (f.fingerprint, m.unknown, "importedFrom.fingerprint"));
                i.add ("date", Node::string (f.date));
                o.add ("importedFrom", i.finish());
            }
            else
            {
                o.add ("importedFrom", Node::null());
            }

            return o.finish();
        }

        Node settings() const
        {
            ObjectOut o (instrument.unknown, "settings");
            o.add ("embedSamplesInSession", Node::boolean (instrument.embedSamplesInSession));
            return o.finish();
        }

        Node globals() const
        {
            ObjectOut o (instrument.unknown, "globals");
            auto g = instrument.globals;

            for (size_t i = 0; i < globalNames.size(); ++i)
            {
                if (i == polyModeGlobal)
                    o.add (globalNames[i], nameNode (g.polyMode, voiceModeNames));
                else
                    o.add (globalNames[i], Node::number (*globalField (g, i)));
            }

            return o.finish();
        }

        static Node envelope (const EnvelopeSettings& e, bool amp, const UnknownProperties& bag, const juce::String& within)
        {
            ObjectOut o (bag, within);
            o.add ("delay", Node::number (e.delay));
            if (! amp)
                o.add ("attack", Node::number (e.attack));
            o.add ("hold", Node::number (e.hold));
            if (! amp)
            {
                o.add ("decay", Node::number (e.decay));
                o.add ("sustain", Node::number (e.sustain));
                o.add ("release", Node::number (e.release));
            }
            o.add ("attackCurve", Node::number (e.attackCurve));
            o.add ("decayCurve", Node::number (e.decayCurve));
            o.add ("releaseCurve", Node::number (e.releaseCurve));
            o.add ("velocity", Node::number (e.velocity));
            return o.finish();
        }

        static Node voice (const VoiceSettings& v)
        {
            const auto& bag = v.unknown;
            ObjectOut o (bag, {});
            o.add ("bendUp", Node::integer (v.bendUp));
            o.add ("bendDown", Node::integer (v.bendDown));
            o.add ("glideMode", nameNode (v.glideMode, glideModeNames));
            o.add ("polyphony", Node::integer (v.polyphony));
            o.add ("flexPolyphony", Node::integer (v.flexPolyphony));

            ObjectOut mpe (bag, "mpe");
            mpe.add ("mode", nameNode (v.mpe, mpeModeNames));
            mpe.add ("bendRange", Node::integer (v.mpeBend));
            o.add ("mpe", mpe.finish());

            o.add ("articulationCc", v.articulationCc < 0 ? Node::null() : Node::integer (v.articulationCc));
            o.add ("volumeCcs", Node::boolean (v.volumeCcs));
            o.add ("seed", Node::integer (v.seed));
            o.add ("drive", Node::number (v.drive));

            ObjectOut filters (bag, "filters");
            filters.add ("routing", nameNode (v.routing, routingNames));
            filters.add ("blend", Node::number (v.blend));
            for (size_t f = 0; f < filterNames.size(); ++f)
            {
                const auto& s = v.filters[f];
                ObjectOut fo (bag, filters.childWithin (filterNames[f]));
                fo.add ("type", nameNode (s.mode, filterTypeNames));
                fo.add ("slope", Node::integer (s.slope24 ? 24 : 12));
                fo.add ("keyTrack", Node::number (s.keyTrack));
                fo.add ("keyCenter", Node::integer (s.keyCenter));
                filters.add (filterNames[f], fo.finish());
            }
            o.add ("filters", filters.finish());

            ObjectOut envelopes (bag, "envelopes");
            for (size_t e = 0; e < envNames.size(); ++e)
                envelopes.add (envNames[e], envelope (v.env[e], e == 0, bag, envelopes.childWithin (envNames[e])));
            o.add ("envelopes", envelopes.finish());

            ObjectOut lfos (bag, "lfos");
            for (size_t l = 0; l < lfoNames.size(); ++l)
            {
                const auto& s = v.lfo[l];
                ObjectOut lo (bag, lfos.childWithin (lfoNames[l]));
                lo.add ("wave", nameNode (s.shape, waveNames));
                lo.add ("rate", Node::number (s.rateHz));
                lo.add ("sync", Node::boolean (s.sync));
                lo.add ("syncRate", Node::string (noteValueText (s.syncRate)));
                lo.add ("mode", Node::string (lfoModeNames[s.poly ? 0 : 1]));
                lo.add ("delay", Node::number (s.delay));
                lo.add ("fade", Node::number (s.fade));
                lo.add ("phase", Node::number (s.phase));
                lo.add ("randomPhase", Node::boolean (s.randomPhase));
                lfos.add (lfoNames[l], lo.finish());
            }
            o.add ("lfos", lfos.finish());

            ObjectOut curve (bag, "velocityCurve");
            if (v.velocityCurve.points.empty())
                curve.add ("preset", nameNode (v.velocityCurve.preset, velocityPresetNames));
            else
                curve.add ("points", breakpoints (v.velocityCurve.points));
            o.add ("velocityCurve", curve.finish());

            if (v.keySwitch.has_value())
            {
                ObjectOut k (bag, "keySwitch");
                k.add ("lo", Node::integer (v.keySwitch->lo));
                k.add ("hi", Node::integer (v.keySwitch->hi));
                k.add ("default", Node::integer (v.keySwitch->defaultKey));
                k.add ("latched", Node::integer (v.keySwitch->latched.value_or (0)), v.keySwitch->latched.has_value());
                o.add ("keySwitch", k.finish());
            }
            else
            {
                o.add ("keySwitch", Node::null());
            }

            return o.finish();
        }

        static Node sample (const SampleRef& s)
        {
            const auto& bag = s.unknown;
            ObjectOut o (bag, {});
            o.add ("id", Node::string (s.id));
            o.add ("name", Node::string (s.name));
            o.add ("path", Node::string (s.path));
            o.add ("absolutePath", Node::string (s.absolutePath));
            o.add ("fingerprint", fingerprintNode (s.fingerprint, bag, "fingerprint"));

            const bool hasContainer = s.container.type != SampleContainer::Type::none;
            ObjectOut c (bag, "container");
            if (hasContainer)
            {
                c.add ("type", nameNode (s.container.type, containerTypeNames));
                if (s.container.type == SampleContainer::Type::zip)
                {
                    c.add ("entry", Node::string (s.container.entry));
                }
                else
                {
                    c.add ("index", Node::integer (s.container.index));
                    c.add ("pair", s.container.pair < 0 ? Node::null() : Node::integer (s.container.pair));
                    c.add ("sampleName", Node::string (s.container.sampleName));
                }
            }
            o.add ("container", c.finish(), hasContainer || o.keeps ("container"));

            ObjectOut i (bag, "info");
            if (s.info.has_value())
            {
                i.add ("frames", Node::integer (s.info->frames));
                i.add ("rate", Node::number (s.info->rate));
                i.add ("channels", Node::integer (s.info->channels));
                i.add ("bits", Node::integer (s.info->bits));
                i.add ("format", Node::string (s.info->format));
            }
            o.add ("info", i.finish(), s.info.has_value() || o.keeps ("info"));
            return o.finish();
        }

        static Node offsets (const Offsets& v, const UnknownProperties& bag, const juce::String& within)
        {
            ObjectOut o (bag, within);

            for (size_t e = 0; e < envNames.size(); ++e)
            {
                ObjectOut eo (bag, o.childWithin (envNames[e]));
                bool any = false;
                for (size_t t = 0; t < envTimeNames.size(); ++t)
                {
                    const auto x = v.envTime[e][t];
                    any = any || ! juce::exactlyEqual (x, 0.0f);
                    eo.add (envTimeNames[t], Node::number (x), ! juce::exactlyEqual (x, 0.0f));
                }
                any = any || ! juce::exactlyEqual (v.envSustain[e], 0.0f);
                eo.add ("sustain", Node::number (v.envSustain[e]), ! juce::exactlyEqual (v.envSustain[e], 0.0f));
                o.add (envNames[e], eo.finish(), any || o.keeps (envNames[e]));
            }

            for (size_t f = 0; f < filterNames.size(); ++f)
            {
                ObjectOut fo (bag, o.childWithin (filterNames[f]));
                const auto cutoff = v.cutoff[f], resonance = v.resonance[f];
                fo.add ("cutoff", Node::number (cutoff), ! juce::exactlyEqual (cutoff, 0.0f));
                fo.add ("resonance", Node::number (resonance), ! juce::exactlyEqual (resonance, 0.0f));
                const bool any = ! juce::exactlyEqual (cutoff, 0.0f) || ! juce::exactlyEqual (resonance, 0.0f);
                o.add (filterNames[f], fo.finish(), any || o.keeps (filterNames[f]));
            }

            o.add ("drive", Node::number (v.drive), ! juce::exactlyEqual (v.drive, 0.0f));
            return o.finish();
        }

        static Node intRange (const UnknownProperties& bag, const juce::String& within, int lo, int hi)
        {
            ObjectOut o (bag, within);
            o.add ("lo", Node::integer (lo));
            o.add ("hi", Node::integer (hi));
            return o.finish();
        }

        static Node floatRange (const UnknownProperties& bag, const juce::String& within, float lo, float hi)
        {
            ObjectOut o (bag, within);
            o.add ("lo", Node::number (lo));
            o.add ("hi", Node::number (hi));
            return o.finish();
        }

        static Node rules (const Rules& r, const UnknownProperties& bag)
        {
            ObjectOut o (bag, "rules");

            if (r.keySwitch.has_value())
            {
                ObjectOut k (bag, "rules.keySwitch");
                k.add ("lo", Node::integer (r.keySwitch->lo));
                k.add ("hi", Node::integer (r.keySwitch->hi));
                k.add ("mode", nameNode (r.keySwitch->mode, keySwitchModeNames));
                o.add ("keySwitch", k.finish());
            }
            else
            {
                o.add ("keySwitch", {}, false);
            }

            auto cc = Node::array();
            for (size_t i = 0; i < r.cc.size(); ++i)
            {
                ObjectOut c (bag, "rules.cc." + juce::String ((int) i));
                c.add ("cc", Node::integer (r.cc[i].cc));
                c.add ("lo", Node::integer (r.cc[i].lo));
                c.add ("hi", Node::integer (r.cc[i].hi));
                cc.push (c.finish());
            }
            o.add ("cc", std::move (cc), ! r.cc.empty());

            o.add ("articulation", r.articulation ? intRange (bag, "rules.articulation", r.articulation->lo, r.articulation->hi) : Node {},
                   r.articulation.has_value());
            o.add ("channel", r.channel ? intRange (bag, "rules.channel", r.channel->lo, r.channel->hi) : Node {},
                   r.channel.has_value());
            o.add ("bend", r.bend ? floatRange (bag, "rules.bend", r.bend->lo, r.bend->hi) : Node {}, r.bend.has_value());
            o.add ("tempo", r.tempo ? floatRange (bag, "rules.tempo", r.tempo->lo, r.tempo->hi) : Node {}, r.tempo.has_value());
            o.add ("trigger", nameNode (r.trigger, triggerNames), r.trigger != Trigger::attack);
            o.add ("releaseIgnoresSustain", Node::boolean (true), r.releaseIgnoresSustain);
            o.add ("releaseDecay", Node::number (r.releaseDecay), ! juce::exactlyEqual (r.releaseDecay, 0.0f));
            o.add ("releaseVelocity", nameNode (r.releaseVelocity, releaseVelocityNames), r.releaseVelocity != ReleaseVelocity::noteOn);

            if (r.roundRobin.has_value())
            {
                ObjectOut rr (bag, "rules.roundRobin");
                rr.add ("chain", Node::string (r.roundRobin->chain));
                rr.add ("position", Node::integer (r.roundRobin->position));
                rr.add ("length", Node::integer (r.roundRobin->length));
                rr.add ("mode", nameNode (r.roundRobin->mode, roundRobinModeNames));
                o.add ("roundRobin", rr.finish());
            }
            else
            {
                o.add ("roundRobin", {}, false);
            }

            return o.finish();
        }

        static void sourceNumber (ObjectOut& o, ModSource source, int number)
        {
            if (source == ModSource::cc)
                o.add ("cc", Node::integer (number));
            else if (source == ModSource::macro)
                o.add ("index", Node::integer (number));
        }

        static Node group (const Group& g)
        {
            const auto& bag = g.unknown;
            ObjectOut o (bag, {});
            o.add ("id", Node::string (g.id));
            o.add ("name", Node::string (g.name));
            o.add ("tint", Node::integer (g.tint));
            o.add ("level", Node::number (g.levelDb));
            o.add ("pan", Node::number (g.pan));
            o.add ("output", Node::integer (g.output));
            o.add ("mute", Node::boolean (g.mute));
            o.add ("solo", Node::boolean (g.solo));
            o.add ("offsets", offsets (g.offsets, bag, "offsets"), ! g.offsets.isZero() || o.keeps ("offsets"));
            o.add ("xfadeCurve", nameNode (g.crossfadeCurve, crossfadeCurveNames));

            ObjectOut source (bag, "xfadeSource");
            source.add ("id", nameNode (g.crossfadeSource, crossfadeSourceNames));
            if (g.crossfadeSource == CrossfadeSource::cc)
                source.add ("cc", Node::integer (g.crossfadeNumber));
            else if (g.crossfadeSource == CrossfadeSource::macro)
                source.add ("index", Node::integer (g.crossfadeNumber));
            o.add ("xfadeSource", source.finish());

            o.add ("rules", rules (g.rules, bag));
            o.add ("voiceLimit", Node::integer (g.voiceLimit));
            o.add ("notePolyphony", Node::integer (g.notePolyphony));
            o.add ("noteSelfMask", Node::boolean (g.noteSelfMask));

            ObjectOut choke (bag, "choke");
            choke.add ("class", Node::integer (g.choke.chokeClass));
            auto chokedBy = Node::array();
            for (int c = 1; c <= maxChokeClasses; ++c)
                if (g.choke.isChokedBy (c))
                    chokedBy.push (Node::integer (c));
            choke.add ("chokedBy", std::move (chokedBy));
            choke.add ("fade", g.choke.fadeIsRelease ? Node::string ("release") : Node::number (g.choke.fade));
            o.add ("choke", choke.finish());

            auto zones = Node::array();
            for (const auto& z : g.zones)
                zones.push (zone (z));
            o.add ("zones", std::move (zones));
            return o.finish();
        }

        static Node zone (const Zone& z)
        {
            const auto& bag = z.unknown;
            ObjectOut o (bag, {});
            o.add ("id", Node::string (z.id));
            o.add ("name", Node::string (z.name));
            o.add ("sample", stringOrNull (z.sampleId));

            ObjectOut key (bag, "key");
            key.add ("lo", Node::integer (z.keyLo));
            key.add ("hi", Node::integer (z.keyHi));
            key.add ("root", Node::integer (z.rootKey));
            o.add ("key", key.finish());

            o.add ("velocity", intRange (bag, "velocity", z.velLo, z.velHi));
            o.add ("fineTune", Node::number (z.fineTune));
            o.add ("pitchTrack", Node::number (z.pitchTracking));
            o.add ("level", Node::number (z.levelDb));
            o.add ("pan", Node::number (z.pan));
            o.add ("keyLevel", Node::number (z.keyScaleDbPerOct));

            const bool fades = z.keyFadeIn != 0 || z.keyFadeOut != 0 || z.velFadeIn != 0 || z.velFadeOut != 0;
            ObjectOut xfade (bag, "xfade");
            ObjectOut xk (bag, "xfade.key");
            xk.add ("in", Node::integer (z.keyFadeIn));
            xk.add ("out", Node::integer (z.keyFadeOut));
            xfade.add ("key", xk.finish());
            ObjectOut xv (bag, "xfade.velocity");
            xv.add ("in", Node::integer (z.velFadeIn));
            xv.add ("out", Node::integer (z.velFadeOut));
            xfade.add ("velocity", xv.finish());
            o.add ("xfade", xfade.finish(), fades || o.keeps ("xfade"));

            o.add ("start", Node::integer (z.start));
            o.add ("end", frameOrNull (z.end));
            o.add ("fadeIn", Node::integer (z.fadeIn));
            o.add ("fadeOut", Node::integer (z.fadeOut));
            o.add ("anchor", Node::integer (z.anchor));
            o.add ("reverse", Node::boolean (z.reverse));
            o.add ("oneShot", Node::boolean (z.oneShot));

            ObjectOut loop (bag, "loop");
            loop.add ("mode", nameNode (z.loop.mode, loopModeNames));
            loop.add ("start", Node::integer (z.loop.start));
            loop.add ("end", frameOrNull (z.loop.end));
            loop.add ("crossfade", Node::integer (z.loop.crossfade));
            loop.add ("crossfadeShape", nameNode (z.loop.crossfadeShape, loopShapeNames));
            loop.add ("crossfadeR", Node::number (z.loop.crossfadeR));
            loop.add ("playToEndOnRelease", Node::boolean (z.loop.playToEndOnRelease));
            o.add ("loop", loop.finish());

            o.add ("output", z.output < 0 ? Node::null() : Node::integer (z.output));

            ObjectOut rr (bag, "roundRobin");
            rr.add ("position", Node::integer (z.rrPosition));
            rr.add ("length", Node::integer (z.rrLength));
            o.add ("roundRobin", rr.finish(), z.rrLength != 0 || z.rrPosition != 0 || o.keeps ("roundRobin"));

            const bool random = ! juce::exactlyEqual (z.randomLo, 0.0f) || ! juce::exactlyEqual (z.randomHi, 1.0f);
            o.add ("random", floatRange (bag, "random", z.randomLo, z.randomHi), random || o.keeps ("random"));
            o.add ("offsets", offsets (z.offsets, bag, "offsets"), ! z.offsets.isZero() || o.keeps ("offsets"));

            if (z.flex.has_value())
            {
                const auto& f = *z.flex;
                ObjectOut fo (f.unknown, {});
                fo.add ("enabled", Node::boolean (f.enabled));
                fo.add ("type", nameNode (f.type, flexTypeNames));
                fo.add ("mode", nameNode (f.mode, flexModeNames));
                fo.add ("speed", Node::number (f.speed));
                fo.add ("tempo", Node::number (f.tempo));
                fo.add ("tempoSource", nameNode (f.tempoSource, tempoSourceNames));
                fo.add ("beats", Node::number (f.beats));
                fo.add ("rendered", stringOrNull (f.renderedSampleId));
                fo.add ("renderedLength", Node::integer (f.renderedLength), f.renderedLength != 0 || fo.keeps ("renderedLength"));
                o.add ("flex", fo.finish());
            }
            else
            {
                o.add ("flex", {}, false);
            }

            ObjectOut slice (bag, "slice");
            slice.add ("index", Node::integer (z.slice.value_or (0)));
            o.add ("slice", slice.finish(), z.slice.has_value() || o.keeps ("slice"));
            return o.finish();
        }

        static Node slot (const MatrixSlot& m)
        {
            const auto& bag = m.unknown;
            ObjectOut o (bag, {});
            o.add ("id", Node::string (m.id));
            o.add ("bypass", Node::boolean (m.bypass));

            if (m.scopeGroupId.isNotEmpty())
            {
                ObjectOut scope (bag, "scope");
                scope.add ("group", Node::string (m.scopeGroupId));
                o.add ("scope", scope.finish());
            }
            else
            {
                o.add ("scope", Node::null());
            }

            ObjectOut source (bag, "source");
            source.add ("id", Node::string (infoOf (m.source.source).id));
            sourceNumber (source, m.source.source, m.source.number);
            source.add ("invert", Node::boolean (m.source.invert));
            ObjectOut curve (bag, "source.curve");
            if (m.source.points.empty())
                curve.add ("preset", nameNode (m.source.curve, curvePresetNames));
            else
                curve.add ("points", breakpoints (m.source.points));
            source.add ("curve", curve.finish());
            o.add ("source", source.finish());

            if (m.via.source != ModSource::none || o.keeps ("via"))
            {
                ObjectOut via (bag, "via");
                via.add ("id", Node::string (infoOf (m.via.source).id));
                sourceNumber (via, m.via.source, m.via.number);
                via.add ("invert", Node::boolean (m.via.invert));
                o.add ("via", via.finish());
            }
            else
            {
                o.add ("via", Node::null());
            }

            ObjectOut target (bag, "target");
            target.add ("id", Node::string (infoOf (m.target).id));
            o.add ("target", target.finish());
            o.add ("amount", Node::number (m.amount));
            o.add ("amountAtViaMin", Node::number (m.amountAtViaMin));
            return o.finish();
        }

        Node macros() const
        {
            auto array = Node::array();
            for (size_t i = 0; i < instrument.macroNames.size(); ++i)
            {
                ObjectOut o (instrument.unknown, "macros." + juce::String ((int) i));
                o.add ("name", Node::string (instrument.macroNames[i]));
                array.push (o.finish());
            }
            return array;
        }

        static Node quick (const QuickSettings& q)
        {
            const auto& bag = q.unknown;
            ObjectOut o (bag, {});
            o.add ("mode", nameNode (q.mode, quickModeNames));
            o.add ("classic", ObjectOut (bag, "classic").finish());
            o.add ("oneShot", ObjectOut (bag, "oneShot").finish());

            ObjectOut slice (bag, "slice");
            slice.add ("method", nameNode (q.slice.method, sliceMethodNames));
            slice.add ("sensitivity", Node::number (q.slice.sensitivity));
            slice.add ("divisions", Node::integer (q.slice.divisions));
            slice.add ("beatDivision", Node::string (noteValueText (q.slice.beatDivision)));
            slice.add ("startKey", Node::integer (q.slice.startKey));
            slice.add ("keyMode", nameNode (q.slice.keyMode, sliceKeyModeNames));
            slice.add ("playMode", nameNode (q.slice.playMode, slicePlayModeNames));
            slice.add ("fadeIn", Node::number (q.slice.fadeIn));
            slice.add ("fadeOut", Node::number (q.slice.fadeOut));
            o.add ("slice", slice.finish());

            ObjectOut record (bag, "record");
            record.add ("start", nameNode (q.record.start, recordStartNames));
            record.add ("threshold", Node::number (q.record.thresholdDb));
            record.add ("maxSeconds", Node::number (q.record.maxSeconds));
            o.add ("record", record.finish());
            return o.finish();
        }

        static Node ui (const InstrumentUi& u)
        {
            const auto& bag = u.unknown;
            ObjectOut o (bag, {});
            o.add ("view", nameNode (u.view, viewNames));

            ObjectOut scope (bag, "scope");
            scope.add ("kind", nameNode (u.scope, scopeKindNames));
            scope.add ("id", Node::string (u.scopeId), u.scopeId.isNotEmpty());
            o.add ("scope", scope.finish());

            ObjectOut selection (bag, "selection");
            auto groups = Node::array(), zones = Node::array();
            for (const auto& id : u.selectedGroups)
                groups.push (Node::string (id));
            for (const auto& id : u.selectedZones)
                zones.push (Node::string (id));
            selection.add ("groups", std::move (groups));
            selection.add ("zones", std::move (zones));
            o.add ("selection", selection.finish());

            ObjectOut map (bag, "map");
            map.add ("keyLo", Node::integer (u.mapKeyLo));
            map.add ("keyHi", Node::integer (u.mapKeyHi));
            map.add ("velocityZoom", Node::number (u.mapVelocityZoom));
            o.add ("map", map.finish());

            ObjectOut wave (bag, "wave");
            wave.add ("zone", stringOrNull (u.waveZoneId));
            wave.add ("start", Node::integer (u.waveStart));
            wave.add ("end", Node::integer (u.waveEnd));
            o.add ("wave", wave.finish());

            ObjectOut mod (bag, "mod");
            mod.add ("slot", stringOrNull (u.modSlotId));
            o.add ("mod", mod.finish());

            ObjectOut sidebar (bag, "sidebar");
            sidebar.add ("mode", nameNode (u.sidebar, sidebarModeNames));
            sidebar.add ("open", Node::boolean (u.sidebarOpen));
            o.add ("sidebar", sidebar.finish());
            return o.finish();
        }
    };

    //==============================================================================
    /** Reads the document in one pass over the bytes; every object keeps what it did not recognise. */
    class DocumentReader
    {
    public:
        DocumentReader (const char* data, size_t size, LoadReport& r) : in (data, size), report (r) {}

        struct Ctx
        {
            UnknownProperties& bag;
            juce::String within, path;
        };

        json::Reader in;
        LoadReport& report;

        std::optional<juce::String> format;
        std::int64_t version = 0, minVersion = 0;
        bool hasVersion = false, hasMinVersion = false;

        //==============================================================================
        void note (Severity severity, const char* code, const juce::String& what, const juce::String& where, const juce::String& message)
        {
            const auto key = std::make_pair (juce::String (code), what);

            if (const auto it = grouped.find (key); it != grouped.end())
            {
                ++report.items[it->second].count;
                return;
            }

            grouped.emplace (key, report.items.size());
            report.items.push_back ({ severity, code, what, where, 1, message });
        }

        static juce::String pathOf (const Ctx& c, const juce::String& key)
        {
            return c.path.isEmpty() ? key : c.path + "." + key;
        }

        void keepUnknown (Ctx& c, const juce::String& key)
        {
            std::string compact;
            if (! in.capture (compact))
                return;

            c.bag.set (c.within, key, fromUtf8 (compact));
            note (Severity::info, "unknownKey", key, pathOf (c, key), "not known to this version of Agate; kept as it is");
        }

        /** A member Agate keeps verbatim in the bag on purpose (Quick's stashed zones): known, so no note. */
        void keepPreserved (Ctx& c, const juce::String& key)
        {
            std::string compact;
            if (! in.capture (compact))
                return;

            accepted (c, key);
            c.bag.set (c.within, key, fromUtf8 (compact));
        }

        void keepWrongType (Ctx& c, const juce::String& key, const char* expected)
        {
            std::string compact;
            if (! in.capture (compact))
                return;

            c.bag.set (c.within, key, fromUtf8 (compact));
            note (Severity::error, "wrongType", key, pathOf (c, key), juce::String ("expected ") + expected + "; kept as it is, the default used");
        }

        static void accepted (Ctx& c, const juce::String& key)
        {
            if (! c.bag.isEmpty())
                c.bag.erase (c.within, key);
        }

        //==============================================================================
        bool readInt64 (Ctx& c, const juce::String& key, std::int64_t& out)
        {
            if (in.peek() != Type::number)
            {
                keepWrongType (c, key, "a whole number");
                return false;
            }

            std::string_view token;
            in.readNumber (token);

            std::int64_t v = 0;
            const auto how = json::parseInt (token, v);

            if (how == json::NumberRead::rounded)
                note (Severity::approximated, "rounded", key, pathOf (c, key), "a fraction where a whole number belongs; rounded");
            else if (how == json::NumberRead::overflow)
                note (Severity::approximated, "clamped", key, pathOf (c, key), "beyond the 64-bit range; clamped");

            out = v;
            accepted (c, key);
            return true;
        }

        bool readInt (Ctx& c, const juce::String& key, int& out)
        {
            std::int64_t v = 0;
            if (! readInt64 (c, key, v))
                return false;

            if (v < INT_MIN || v > INT_MAX)
                note (Severity::approximated, "clamped", key, pathOf (c, key), "beyond the 32-bit range; clamped");

            out = (int) std::clamp<std::int64_t> (v, INT_MIN, INT_MAX);
            return true;
        }

        template <typename T>
        bool readReal (Ctx& c, const juce::String& key, T& out)
        {
            if (in.peek() != Type::number)
            {
                keepWrongType (c, key, "a number");
                return false;
            }

            std::string_view token;
            in.readNumber (token);

            T v {};
            json::NumberRead how;
            if constexpr (std::is_same_v<T, float>)
                how = json::parseFloat (token, v);
            else
                how = json::parseDouble (token, v);

            if (how == json::NumberRead::overflow)
                note (Severity::approximated, "clamped", key, pathOf (c, key), "beyond the number range; clamped");

            out = v;
            accepted (c, key);
            return true;
        }

        bool readFloat (Ctx& c, const juce::String& key, float& out) { return readReal (c, key, out); }
        bool readDouble (Ctx& c, const juce::String& key, double& out) { return readReal (c, key, out); }

        bool readBool (Ctx& c, const juce::String& key, bool& out)
        {
            if (in.peek() != Type::boolean)
            {
                keepWrongType (c, key, "true or false");
                return false;
            }

            in.readBool (out);
            accepted (c, key);
            return true;
        }

        bool readString (Ctx& c, const juce::String& key, juce::String& out)
        {
            if (in.peek() != Type::string)
            {
                keepWrongType (c, key, "a string");
                return false;
            }

            in.readString (out);
            accepted (c, key);
            return true;
        }

        /** A string, or null for none (empty). */
        bool readOptionalString (Ctx& c, const juce::String& key, juce::String& out)
        {
            if (in.peek() == Type::null)
            {
                in.readNull();
                out = {};
                accepted (c, key);
                return true;
            }

            return readString (c, key, out);
        }

        /** A name from a frozen list; an unknown one is kept in place of the field, which keeps its default. */
        template <typename Lookup>
        std::optional<int> readName (Ctx& c, const juce::String& key, Lookup&& find)
        {
            if (in.peek() != Type::string)
            {
                keepWrongType (c, key, "a name");
                return std::nullopt;
            }

            std::string s;
            in.readString (s);

            if (const auto index = find (std::string_view (s)))
            {
                accepted (c, key);
                return index;
            }

            c.bag.set (c.within, key, fromUtf8 (json::quote (s)));
            note (Severity::unsupported, "unknownValue", key, pathOf (c, key),
                  "\"" + fromUtf8 (s) + "\" is not known to this version of Agate; kept, the default used");
            return std::nullopt;
        }

        template <typename E, size_t N>
        bool readEnum (Ctx& c, const juce::String& key, E& out, const Names<N>& names)
        {
            if (const auto index = readName (c, key, [&] (std::string_view s) { return lookup (s, names); }))
            {
                out = (E) *index;
                return true;
            }
            return false;
        }

        //==============================================================================
        template <typename Member>
        void readMembers (Ctx& c, Member&& member)
        {
            if (! in.enterObject())
                return;

            juce::String key;
            while (in.nextMember (key))
                if (! member (key))
                    keepUnknown (c, key);
        }

        /** A nested object whose unknown members go to the same bag, under `within.key`. */
        template <typename Member>
        bool readChild (Ctx& c, const juce::String& key, Member&& member)
        {
            if (in.peek() != Type::object)
            {
                keepWrongType (c, key, "an object");
                return false;
            }

            accepted (c, key);
            Ctx inner { c.bag, join (c.within, key), pathOf (c, key) };
            readMembers (inner, [&] (const juce::String& k) { return member (inner, k); });
            return true;
        }

        /** True when the value is an object whose members go to a bag of its own (the caller reads it). */
        bool ownObject (Ctx& c, const juce::String& key)
        {
            if (in.peek() != Type::object)
            {
                keepWrongType (c, key, "an object");
                return false;
            }

            accepted (c, key);
            return true;
        }

        /** An array of objects that own their bags; an item that is not an object is dropped and reported. */
        template <typename Item>
        void readObjectArray (Ctx& c, const juce::String& key, Item&& item)
        {
            if (in.peek() != Type::array)
            {
                keepWrongType (c, key, "an array");
                return;
            }

            accepted (c, key);
            in.enterArray();

            for (int index = 0; in.nextItem(); ++index)
            {
                const auto where = pathOf (c, key) + "[" + juce::String (index) + "]";

                if (in.peek() != Type::object)
                {
                    in.skip();
                    note (Severity::error, "droppedItem", key, where, "an item that is not an object; dropped");
                    continue;
                }

                item (where, index);
            }
        }

        /** An array of scalars, parsed whole: if any item has the wrong type, the array stands in for the field. */
        template <typename Parse>
        bool readScalarArray (Ctx& c, const juce::String& key, Parse&& parse)
        {
            std::string compact;
            if (! in.capture (compact))
                return false;

            json::Reader sub (compact.data(), compact.size());
            if (sub.enterArray() && parse (sub) && ! sub.failed() && sub.atEnd())
            {
                accepted (c, key);
                return true;
            }

            c.bag.set (c.within, key, fromUtf8 (compact));
            note (Severity::error, "wrongType", key, pathOf (c, key), "not the expected array; kept as it is, the default used");
            return false;
        }

        bool readStrings (Ctx& c, const juce::String& key, std::vector<juce::String>& out)
        {
            std::vector<juce::String> values;
            const auto ok = readScalarArray (c, key, [&] (json::Reader& r)
            {
                while (r.nextItem())
                {
                    juce::String s;
                    if (r.peek() != Type::string || ! r.readString (s))
                        return false;
                    values.push_back (s);
                }
                return true;
            });

            if (ok)
                out = std::move (values);
            return ok;
        }

        bool readBreakpoints (Ctx& c, const juce::String& key, Breakpoints& out)
        {
            Breakpoints points;
            const auto ok = readScalarArray (c, key, [&] (json::Reader& r)
            {
                while (r.nextItem())
                {
                    float xy[2] {};
                    if (! r.enterArray())
                        return false;

                    int n = 0;
                    while (r.nextItem())
                    {
                        std::string_view token;
                        if (n >= 2 || r.peek() != Type::number || ! r.readNumber (token))
                            return false;
                        json::parseFloat (token, xy[n++]);
                    }

                    if (n != 2)
                        return false;
                    points.emplace_back (xy[0], xy[1]);
                }
                return true;
            });

            if (ok)
                out = std::move (points);
            return ok;
        }

        bool readFingerprint (Ctx& c, const juce::String& key, Fingerprint& out)
        {
            if (in.peek() == Type::null)
            {
                in.readNull();
                out = {};
                accepted (c, key);
                return true;
            }

            Fingerprint f;
            const bool ok = readChild (c, key, [&] (Ctx& o, const juce::String& k)
            {
                if (k == "size")
                {
                    readInt64 (o, k, f.size);
                }
                else if (k == "xxh64")
                {
                    if (in.peek() != Type::string)
                        return keepWrongType (o, k, "16 hex digits"), true;

                    std::string s;
                    in.readString (s);
                    if (const auto v = fromHex (fromUtf8 (s)))
                    {
                        f.xxh64 = *v;
                        accepted (o, k);
                    }
                    else
                    {
                        o.bag.set (o.within, k, fromUtf8 (json::quote (s)));
                        note (Severity::error, "wrongType", k, pathOf (o, k), "expected 16 hex digits; kept as it is");
                    }
                }
                else
                {
                    return false;
                }
                return true;
            });

            if (ok)
                out = f;
            return ok;
        }

        //==============================================================================
        void readInstrument (Instrument& instrument)
        {
            Ctx c { instrument.unknown, {}, {} };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "format")
                {
                    juce::String f;
                    if (in.peek() == Type::string && in.readString (f))
                        format = f;
                    else
                        in.skip();
                }
                else if (key == "version")
                {
                    hasVersion = readVersion (c, key, version);
                }
                else if (key == "minReaderVersion")
                {
                    hasMinVersion = readVersion (c, key, minVersion);
                }
                else if (key == "meta")
                {
                    if (ownObject (c, key))
                        readMeta (instrument.meta);
                }
                else if (key == "settings")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k != "embedSamplesInSession")
                            return false;
                        readBool (o, k, instrument.embedSamplesInSession);
                        return true;
                    });
                }
                else if (key == "globals")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k) { return readGlobal (o, k, instrument.globals); });
                }
                else if (key == "voice")
                {
                    if (ownObject (c, key))
                        readVoice (instrument.voice);
                }
                else if (key == "samples")
                {
                    instrument.samples.clear();
                    readObjectArray (c, key, [&] (const juce::String& where, int)
                    {
                        instrument.samples.emplace_back();
                        readSample (instrument.samples.back(), where);
                    });
                }
                else if (key == "groups")
                {
                    instrument.groups.clear();
                    readObjectArray (c, key, [&] (const juce::String& where, int)
                    {
                        instrument.groups.emplace_back();
                        readGroup (instrument.groups.back(), where);
                    });
                }
                else if (key == "matrix")
                {
                    instrument.matrix.clear();
                    readObjectArray (c, key, [&] (const juce::String& where, int)
                    {
                        instrument.matrix.emplace_back();
                        readSlot (instrument.matrix.back(), where);
                    });
                }
                else if (key == "macros")
                {
                    readMacros (c, instrument);
                }
                else if (key == "quick")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        instrument.quick.reset();
                        accepted (c, key);
                    }
                    else if (in.peek() == Type::object)
                    {
                        accepted (c, key);
                        instrument.quick.emplace();
                        readQuick (*instrument.quick);
                    }
                    else
                    {
                        keepWrongType (c, key, "an object or null");
                    }
                }
                else if (key == "ui")
                {
                    if (ownObject (c, key))
                        readUi (instrument.ui);
                }
                else if (key == "extensions")
                {
                    if (in.peek() != Type::object)
                        return keepWrongType (c, key, "an object"), true;

                    accepted (c, key);
                    instrument.extensions = {};
                    Ctx e { instrument.extensions, {}, "extensions" };
                    in.enterObject();
                    juce::String k;
                    while (in.nextMember (k))
                    {
                        std::string compact;
                        if (in.capture (compact))
                            e.bag.set ({}, k, fromUtf8 (compact));
                    }
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        /** `version` or `minReaderVersion`; a value above this reader's is kept so a re-save does not claim an older schema. */
        bool readVersion (Ctx& c, const juce::String& key, std::int64_t& out)
        {
            if (! readInt64 (c, key, out))
                return false;

            if (out > documentVersion)
                c.bag.set ({}, key, juce::String (out));
            return true;
        }

        bool readGlobal (Ctx& o, const juce::String& key, Globals& g)
        {
            for (size_t i = 0; i < globalNames.size(); ++i)
            {
                if (key != keyString (globalNames[i]))
                    continue;

                if (i == polyModeGlobal)
                    readEnum (o, key, g.polyMode, voiceModeNames);
                else
                    readFloat (o, key, *globalField (g, i));
                return true;
            }
            return false;
        }

        void readMeta (Meta& m)
        {
            Ctx c { m.unknown, {}, "meta" };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "name") readString (c, key, m.name);
                else if (key == "author") readString (c, key, m.author);
                else if (key == "description") readString (c, key, m.description);
                else if (key == "category") readString (c, key, m.category);
                else if (key == "keywords") readStrings (c, key, m.keywords);
                else if (key == "licence")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        m.licence.reset();
                        accepted (c, key);
                    }
                    else
                    {
                        Licence l;
                        if (readChild (c, key, [&] (Ctx& o, const juce::String& k)
                            {
                                if (k == "spdx") readString (o, k, l.spdx);
                                else if (k == "attribution") readString (o, k, l.attribution);
                                else if (k == "url") readString (o, k, l.url);
                                else return false;
                                return true;
                            }))
                            m.licence = l;
                    }
                }
                else if (key == "generator")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "name") readString (o, k, m.generatorName);
                        else if (k == "version") readString (o, k, m.generatorVersion);
                        else return false;
                        return true;
                    });
                }
                else if (key == "importedFrom")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        m.importedFrom.reset();
                        accepted (c, key);
                    }
                    else
                    {
                        ImportedFrom f;
                        if (readChild (c, key, [&] (Ctx& o, const juce::String& k)
                            {
                                if (k == "format") readString (o, k, f.format);
                                else if (k == "path") readString (o, k, f.path);
                                else if (k == "fingerprint") readFingerprint (o, k, f.fingerprint);
                                else if (k == "date") readString (o, k, f.date);
                                else return false;
                                return true;
                            }))
                            m.importedFrom = f;
                    }
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        void readEnvelope (Ctx& o, EnvelopeSettings& e, bool amp)
        {
            readMembers (o, [&] (const juce::String& k)
            {
                if (k == "delay") readFloat (o, k, e.delay);
                else if (k == "hold") readFloat (o, k, e.hold);
                else if (k == "attackCurve") readFloat (o, k, e.attackCurve);
                else if (k == "decayCurve") readFloat (o, k, e.decayCurve);
                else if (k == "releaseCurve") readFloat (o, k, e.releaseCurve);
                else if (k == "velocity") readFloat (o, k, e.velocity);
                // ENV 1's attack, decay, sustain and release are the host parameters, in `globals`.
                else if (amp) return false;
                else if (k == "attack") readFloat (o, k, e.attack);
                else if (k == "decay") readFloat (o, k, e.decay);
                else if (k == "sustain") readFloat (o, k, e.sustain);
                else if (k == "release") readFloat (o, k, e.release);
                else return false;
                return true;
            });
        }

        void readVoice (VoiceSettings& v)
        {
            Ctx c { v.unknown, {}, "voice" };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "bendUp") readInt (c, key, v.bendUp);
                else if (key == "bendDown") readInt (c, key, v.bendDown);
                else if (key == "glideMode") readEnum (c, key, v.glideMode, glideModeNames);
                else if (key == "polyphony") readInt (c, key, v.polyphony);
                else if (key == "flexPolyphony") readInt (c, key, v.flexPolyphony);
                else if (key == "mpe")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "mode") readEnum (o, k, v.mpe, mpeModeNames);
                        else if (k == "bendRange") readInt (o, k, v.mpeBend);
                        else return false;
                        return true;
                    });
                }
                else if (key == "articulationCc")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        v.articulationCc = -1;
                        accepted (c, key);
                    }
                    else
                    {
                        readInt (c, key, v.articulationCc);
                    }
                }
                else if (key == "volumeCcs") readBool (c, key, v.volumeCcs);
                else if (key == "seed")
                {
                    std::int64_t seed = 0;
                    if (readInt64 (c, key, seed))
                    {
                        if (seed < 0 || seed > (std::int64_t) UINT32_MAX)
                            note (Severity::approximated, "clamped", key, pathOf (c, key), "beyond 32 bits; clamped");
                        v.seed = (std::uint32_t) std::clamp<std::int64_t> (seed, 0, (std::int64_t) UINT32_MAX);
                    }
                }
                else if (key == "drive") readFloat (c, key, v.drive);
                else if (key == "filters")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "routing") return readEnum (o, k, v.routing, routingNames), true;
                        if (k == "blend") return readFloat (o, k, v.blend), true;

                        for (size_t f = 0; f < filterNames.size(); ++f)
                        {
                            if (k != keyString (filterNames[f]))
                                continue;

                            auto& s = v.filters[f];
                            readChild (o, k, [&] (Ctx& fo, const juce::String& fk)
                            {
                                if (fk == "type") readEnum (fo, fk, s.mode, filterTypeNames);
                                else if (fk == "slope") readSlope (fo, fk, s.slope24);
                                else if (fk == "keyTrack") readFloat (fo, fk, s.keyTrack);
                                else if (fk == "keyCenter") readInt (fo, fk, s.keyCenter);
                                else return false;
                                return true;
                            });
                            return true;
                        }
                        return false;
                    });
                }
                else if (key == "envelopes")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        for (size_t e = 0; e < envNames.size(); ++e)
                        {
                            if (k != keyString (envNames[e]))
                                continue;

                            if (in.peek() != Type::object)
                                return keepWrongType (o, k, "an object"), true;

                            accepted (o, k);
                            Ctx eo { o.bag, join (o.within, k), pathOf (o, k) };
                            readEnvelope (eo, v.env[e], e == 0);
                            return true;
                        }
                        return false;
                    });
                }
                else if (key == "lfos")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        for (size_t l = 0; l < lfoNames.size(); ++l)
                        {
                            if (k != keyString (lfoNames[l]))
                                continue;

                            auto& s = v.lfo[l];
                            readChild (o, k, [&] (Ctx& lo, const juce::String& lk)
                            {
                                if (lk == "wave") readEnum (lo, lk, s.shape, waveNames);
                                else if (lk == "rate") readFloat (lo, lk, s.rateHz);
                                else if (lk == "sync") readBool (lo, lk, s.sync);
                                else if (lk == "syncRate") readNoteValue (lo, lk, s.syncRate);
                                else if (lk == "mode")
                                {
                                    if (const auto m = readName (lo, lk, [] (std::string_view n) { return lookup (n, lfoModeNames); }))
                                        s.poly = *m == 0;
                                }
                                else if (lk == "delay") readFloat (lo, lk, s.delay);
                                else if (lk == "fade") readFloat (lo, lk, s.fade);
                                else if (lk == "phase") readFloat (lo, lk, s.phase);
                                else if (lk == "randomPhase") readBool (lo, lk, s.randomPhase);
                                else return false;
                                return true;
                            });
                            return true;
                        }
                        return false;
                    });
                }
                else if (key == "velocityCurve")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "preset") readEnum (o, k, v.velocityCurve.preset, velocityPresetNames);
                        else if (k == "points") readBreakpoints (o, k, v.velocityCurve.points);
                        else return false;
                        return true;
                    });
                }
                else if (key == "keySwitch")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        v.keySwitch.reset();
                        accepted (c, key);
                    }
                    else
                    {
                        KeySwitchRange k;
                        bool hasDefault = false;
                        if (readChild (c, key, [&] (Ctx& o, const juce::String& kk)
                            {
                                if (kk == "lo") readInt (o, kk, k.lo);
                                else if (kk == "hi") readInt (o, kk, k.hi);
                                else if (kk == "default") hasDefault = readInt (o, kk, k.defaultKey);
                                else if (kk == "latched")
                                {
                                    int latched = 0;
                                    if (readInt (o, kk, latched))
                                        k.latched = latched;
                                }
                                else return false;
                                return true;
                            }))
                        {
                            if (! hasDefault)
                                k.defaultKey = k.lo;
                            v.keySwitch = k;
                        }
                    }
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        void readSlope (Ctx& o, const juce::String& key, bool& slope24)
        {
            if (in.peek() != Type::number)
                return keepWrongType (o, key, "12 or 24");

            std::string_view token;
            in.readNumber (token);
            std::int64_t v = 0;

            if (json::parseInt (token, v) == json::NumberRead::exact && (v == 12 || v == 24))
            {
                slope24 = v == 24;
                accepted (o, key);
                return;
            }

            o.bag.set (o.within, key, fromUtf8 (std::string (token)));
            note (Severity::unsupported, "unknownValue", key, pathOf (o, key), "a slope other than 12 or 24; kept, the default used");
        }

        void readNoteValue (Ctx& o, const juce::String& key, NoteValue& out)
        {
            if (const auto i = readName (o, key, [] (std::string_view s) -> std::optional<int>
                {
                    if (const auto v = parseNoteValue (s))
                        return (int) v->division * 3 + (int) v->feel;
                    return std::nullopt;
                }))
                out = { (SyncDivision) (*i / 3), (SyncFeel) (*i % 3) };
        }

        void readSample (SampleRef& s, const juce::String& where)
        {
            Ctx c { s.unknown, {}, where };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "id") readString (c, key, s.id);
                else if (key == "name") readString (c, key, s.name);
                else if (key == "path") readString (c, key, s.path);
                else if (key == "absolutePath") readString (c, key, s.absolutePath);
                else if (key == "fingerprint") readFingerprint (c, key, s.fingerprint);
                else if (key == "container")
                {
                    SampleContainer container;
                    if (readChild (c, key, [&] (Ctx& o, const juce::String& k)
                        {
                            if (k == "type") readEnum (o, k, container.type, containerTypeNames);
                            else if (k == "entry") readString (o, k, container.entry);
                            else if (k == "index") readInt (o, k, container.index);
                            else if (k == "pair")
                            {
                                if (in.peek() == Type::null)
                                {
                                    in.readNull();
                                    container.pair = -1;
                                    accepted (o, k);
                                }
                                else
                                {
                                    readInt (o, k, container.pair);
                                }
                            }
                            else if (k == "sampleName") readString (o, k, container.sampleName);
                            else return false;
                            return true;
                        }))
                        s.container = container;
                }
                else if (key == "info")
                {
                    SampleInfo info;
                    if (readChild (c, key, [&] (Ctx& o, const juce::String& k)
                        {
                            if (k == "frames") readInt64 (o, k, info.frames);
                            else if (k == "rate") readDouble (o, k, info.rate);
                            else if (k == "channels") readInt (o, k, info.channels);
                            else if (k == "bits") readInt (o, k, info.bits);
                            else if (k == "format") readString (o, k, info.format);
                            else return false;
                            return true;
                        }))
                        s.info = info;
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        void readOffsets (Ctx& c, const juce::String& key, Offsets& v)
        {
            readChild (c, key, [&] (Ctx& o, const juce::String& k)
            {
                if (k == "drive")
                    return readFloat (o, k, v.drive), true;

                for (size_t e = 0; e < envNames.size(); ++e)
                {
                    if (k != keyString (envNames[e]))
                        continue;

                    readChild (o, k, [&] (Ctx& eo, const juce::String& ek)
                    {
                        if (ek == "sustain")
                            return readFloat (eo, ek, v.envSustain[e]), true;

                        for (size_t t = 0; t < envTimeNames.size(); ++t)
                            if (ek == keyString (envTimeNames[t]))
                                return readFloat (eo, ek, v.envTime[e][t]), true;

                        return false;
                    });
                    return true;
                }

                for (size_t f = 0; f < filterNames.size(); ++f)
                {
                    if (k != keyString (filterNames[f]))
                        continue;

                    readChild (o, k, [&] (Ctx& fo, const juce::String& fk)
                    {
                        if (fk == "cutoff") readFloat (fo, fk, v.cutoff[f]);
                        else if (fk == "resonance") readFloat (fo, fk, v.resonance[f]);
                        else return false;
                        return true;
                    });
                    return true;
                }

                return false;
            });
        }

        template <typename Range>
        bool readRange (Ctx& c, const juce::String& key, Range& range)
        {
            Range r = range;
            const auto ok = readChild (c, key, [&] (Ctx& o, const juce::String& k)
            {
                if (k == "lo") readNumberField (o, k, r.lo);
                else if (k == "hi") readNumberField (o, k, r.hi);
                else return false;
                return true;
            });

            if (ok)
                range = r;
            return ok;
        }

        bool readNumberField (Ctx& c, const juce::String& key, int& out) { return readInt (c, key, out); }
        bool readNumberField (Ctx& c, const juce::String& key, float& out) { return readFloat (c, key, out); }

        template <typename Range>
        void readOptionalRange (Ctx& c, const juce::String& key, std::optional<Range>& out)
        {
            Range r;
            if (readRange (c, key, r))
                out = r;
        }

        void readRules (Ctx& c, const juce::String& key, Rules& r)
        {
            readChild (c, key, [&] (Ctx& o, const juce::String& k)
            {
                if (k == "keySwitch")
                {
                    KeySwitchRule ks;
                    if (readChild (o, k, [&] (Ctx& ko, const juce::String& kk)
                        {
                            if (kk == "lo") readInt (ko, kk, ks.lo);
                            else if (kk == "hi") readInt (ko, kk, ks.hi);
                            else if (kk == "mode") readEnum (ko, kk, ks.mode, keySwitchModeNames);
                            else return false;
                            return true;
                        }))
                        r.keySwitch = ks;
                }
                else if (k == "cc")
                {
                    if (in.peek() != Type::array)
                        return keepWrongType (o, k, "an array"), true;

                    accepted (o, k);
                    r.cc.clear();
                    in.enterArray();

                    for (int index = 0; in.nextItem(); ++index)
                    {
                        const auto item = juce::String (index);

                        if (in.peek() != Type::object)
                        {
                            in.skip();
                            note (Severity::error, "droppedItem", k, pathOf (o, k) + "[" + item + "]", "an item that is not an object; dropped");
                            continue;
                        }

                        CcRule rule;
                        Ctx io { o.bag, join (o.within, k) + "." + juce::String ((int) r.cc.size()), pathOf (o, k) + "[" + item + "]" };
                        readMembers (io, [&] (const juce::String& ck)
                        {
                            if (ck == "cc") readInt (io, ck, rule.cc);
                            else if (ck == "lo") readInt (io, ck, rule.lo);
                            else if (ck == "hi") readInt (io, ck, rule.hi);
                            else return false;
                            return true;
                        });
                        r.cc.push_back (rule);
                    }
                }
                else if (k == "articulation") readOptionalRange (o, k, r.articulation);
                else if (k == "channel")
                {
                    IntRange range { 1, 16 };
                    if (readRange (o, k, range))
                        r.channel = range;
                }
                else if (k == "bend")
                {
                    FloatRange range { -1.0f, 1.0f };
                    if (readRange (o, k, range))
                        r.bend = range;
                }
                else if (k == "tempo")
                {
                    FloatRange range { 0.0f, 999.0f };
                    if (readRange (o, k, range))
                        r.tempo = range;
                }
                else if (k == "trigger") readEnum (o, k, r.trigger, triggerNames);
                else if (k == "releaseIgnoresSustain") readBool (o, k, r.releaseIgnoresSustain);
                else if (k == "releaseDecay") readFloat (o, k, r.releaseDecay);
                else if (k == "releaseVelocity") readEnum (o, k, r.releaseVelocity, releaseVelocityNames);
                else if (k == "roundRobin")
                {
                    RoundRobinRule rr;
                    if (readChild (o, k, [&] (Ctx& ro, const juce::String& rk)
                        {
                            if (rk == "chain") readString (ro, rk, rr.chain);
                            else if (rk == "position") readInt (ro, rk, rr.position);
                            else if (rk == "length") readInt (ro, rk, rr.length);
                            else if (rk == "mode") readEnum (ro, rk, rr.mode, roundRobinModeNames);
                            else return false;
                            return true;
                        }))
                        r.roundRobin = rr;
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        /** A source's CC or macro number, read before or after its id; a number the id does not use is kept as unknown. */
        struct SourceNumbers
        {
            std::optional<std::int64_t> cc, index;
        };

        void readSourceNumber (Ctx& o, const juce::String& key, SourceNumbers& numbers)
        {
            std::int64_t v = 0;
            if (readInt64 (o, key, v))
                (key == "cc" ? numbers.cc : numbers.index) = v;
        }

        void resolveSourceNumber (Ctx& o, int kind, const SourceNumbers& numbers, int& number)
        {
            auto keep = [&] (const char* key, std::int64_t v)
            {
                o.bag.set (o.within, key, juce::String (v));
                note (Severity::info, "unknownKey", key, pathOf (o, key), "not used by this source; kept as it is");
            };

            const auto clampInt = [] (std::int64_t v) { return (int) std::clamp<std::int64_t> (v, INT_MIN, INT_MAX); };

            if (numbers.cc)
            {
                if (kind == 1)
                    number = clampInt (*numbers.cc);
                else
                    keep ("cc", *numbers.cc);
            }

            if (numbers.index)
            {
                if (kind == 2)
                    number = clampInt (*numbers.index);
                else
                    keep ("index", *numbers.index);
            }
        }

        void readGroup (Group& g, const juce::String& where)
        {
            Ctx c { g.unknown, {}, where };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "id") readString (c, key, g.id);
                else if (key == "name") readString (c, key, g.name);
                else if (key == "tint") readInt (c, key, g.tint);
                else if (key == "level") readFloat (c, key, g.levelDb);
                else if (key == "pan") readFloat (c, key, g.pan);
                else if (key == "output") readInt (c, key, g.output);
                else if (key == "mute") readBool (c, key, g.mute);
                else if (key == "solo") readBool (c, key, g.solo);
                else if (key == "offsets") readOffsets (c, key, g.offsets);
                else if (key == "xfadeCurve") readEnum (c, key, g.crossfadeCurve, crossfadeCurveNames);
                else if (key == "xfadeSource")
                {
                    SourceNumbers numbers;
                    const auto ok = readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "id") readEnum (o, k, g.crossfadeSource, crossfadeSourceNames);
                        else if (k == "cc" || k == "index") readSourceNumber (o, k, numbers);
                        else return false;
                        return true;
                    });

                    if (ok)
                    {
                        Ctx o { g.unknown, key, pathOf (c, key) };
                        resolveSourceNumber (o, (int) g.crossfadeSource, numbers, g.crossfadeNumber);
                    }
                }
                else if (key == "rules") readRules (c, key, g.rules);
                else if (key == "voiceLimit") readInt (c, key, g.voiceLimit);
                else if (key == "notePolyphony") readInt (c, key, g.notePolyphony);
                else if (key == "noteSelfMask") readBool (c, key, g.noteSelfMask);
                else if (key == "choke")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "class") readInt (o, k, g.choke.chokeClass);
                        else if (k == "chokedBy") readChokedBy (o, k, g.choke.chokedBy);
                        else if (k == "fade")
                        {
                            if (in.peek() == Type::string)
                            {
                                if (readName (o, k, [] (std::string_view s) -> std::optional<int>
                                    { return s == "release" ? std::optional<int> (0) : std::nullopt; }))
                                    g.choke.fadeIsRelease = true;
                            }
                            else if (readFloat (o, k, g.choke.fade))
                            {
                                g.choke.fadeIsRelease = false;
                            }
                        }
                        else return false;
                        return true;
                    });
                }
                else if (key == "extensions" && in.peek() == Type::object) keepPreserved (c, key);   // importers' additive data (NOTES.md, Groups)
                else if (key == "zones")
                {
                    g.zones.clear();
                    readObjectArray (c, key, [&] (const juce::String& zoneWhere, int)
                    {
                        g.zones.emplace_back();
                        readZone (g.zones.back(), zoneWhere);
                    });
                }
                else
                {
                    return false;
                }
                return true;
            });
        }

        void readChokedBy (Ctx& o, const juce::String& key, std::uint32_t& out)
        {
            std::uint32_t mask = 0;
            bool outside = false;

            const auto ok = readScalarArray (o, key, [&] (json::Reader& r)
            {
                while (r.nextItem())
                {
                    std::string_view token;
                    std::int64_t c = 0;
                    if (r.peek() != Type::number || ! r.readNumber (token))
                        return false;

                    json::parseInt (token, c);
                    if (c >= 1 && c <= maxChokeClasses)
                        mask |= 1u << (c - 1);
                    else
                        outside = true;
                }
                return true;
            });

            if (! ok)
                return;

            if (outside)
                note (Severity::approximated, "clamped", key, pathOf (o, key), "classes outside 1 … 32 dropped");
            out = mask;
        }

        void readZone (Zone& z, const juce::String& where)
        {
            Ctx c { z.unknown, {}, where };
            bool hasAnchor = false, hasLoopStart = false;

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "id") readString (c, key, z.id);
                else if (key == "name") readString (c, key, z.name);
                else if (key == "sample") readOptionalString (c, key, z.sampleId);
                else if (key == "extensions" && in.peek() == Type::object) keepPreserved (c, key);
                else if (key == "key")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "lo") readInt (o, k, z.keyLo);
                        else if (k == "hi") readInt (o, k, z.keyHi);
                        else if (k == "root") readInt (o, k, z.rootKey);
                        else return false;
                        return true;
                    });
                }
                else if (key == "velocity")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "lo") readInt (o, k, z.velLo);
                        else if (k == "hi") readInt (o, k, z.velHi);
                        else return false;
                        return true;
                    });
                }
                else if (key == "fineTune") readFloat (c, key, z.fineTune);
                else if (key == "pitchTrack") readFloat (c, key, z.pitchTracking);
                else if (key == "level") readFloat (c, key, z.levelDb);
                else if (key == "pan") readFloat (c, key, z.pan);
                else if (key == "keyLevel") readFloat (c, key, z.keyScaleDbPerOct);
                else if (key == "xfade")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        const bool keys = k == "key";
                        if (! keys && k != "velocity")
                            return false;

                        readChild (o, k, [&] (Ctx& fo, const juce::String& fk)
                        {
                            if (fk == "in") readInt (fo, fk, keys ? z.keyFadeIn : z.velFadeIn);
                            else if (fk == "out") readInt (fo, fk, keys ? z.keyFadeOut : z.velFadeOut);
                            else return false;
                            return true;
                        });
                        return true;
                    });
                }
                else if (key == "start") readInt64 (c, key, z.start);
                else if (key == "end") readOptionalFrame (c, key, z.end);
                else if (key == "fadeIn") readInt64 (c, key, z.fadeIn);
                else if (key == "fadeOut") readInt64 (c, key, z.fadeOut);
                else if (key == "anchor") hasAnchor = readInt64 (c, key, z.anchor);
                else if (key == "reverse") readBool (c, key, z.reverse);
                else if (key == "oneShot") readBool (c, key, z.oneShot);
                else if (key == "loop")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        auto& l = z.loop;
                        if (k == "mode") readEnum (o, k, l.mode, loopModeNames);
                        else if (k == "start") hasLoopStart = readInt64 (o, k, l.start);
                        else if (k == "end") readOptionalFrame (o, k, l.end);
                        else if (k == "crossfade") readInt64 (o, k, l.crossfade);
                        else if (k == "crossfadeShape") readEnum (o, k, l.crossfadeShape, loopShapeNames);
                        else if (k == "crossfadeR") readFloat (o, k, l.crossfadeR);
                        else if (k == "playToEndOnRelease") readBool (o, k, l.playToEndOnRelease);
                        else return false;
                        return true;
                    });
                }
                else if (key == "output")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        z.output = -1;
                        accepted (c, key);
                    }
                    else
                    {
                        readInt (c, key, z.output);
                    }
                }
                else if (key == "roundRobin")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "position") readInt (o, k, z.rrPosition);
                        else if (k == "length") readInt (o, k, z.rrLength);
                        else return false;
                        return true;
                    });
                }
                else if (key == "random")
                {
                    FloatRange r { z.randomLo, z.randomHi };
                    if (readRange (c, key, r))
                    {
                        z.randomLo = r.lo;
                        z.randomHi = r.hi;
                    }
                }
                else if (key == "offsets") readOffsets (c, key, z.offsets);
                else if (key == "flex")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        z.flex.reset();
                        accepted (c, key);
                    }
                    else if (in.peek() == Type::object)
                    {
                        accepted (c, key);
                        z.flex.emplace();
                        readFlex (*z.flex, pathOf (c, key));
                    }
                    else
                    {
                        keepWrongType (c, key, "an object or null");
                    }
                }
                else if (key == "slice")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        z.slice.reset();
                        accepted (c, key);
                    }
                    else
                    {
                        int index = 0;
                        if (readChild (c, key, [&] (Ctx& o, const juce::String& k)
                            {
                                if (k != "index")
                                    return false;
                                readInt (o, k, index);
                                return true;
                            }))
                            z.slice = index;
                    }
                }
                else
                {
                    return false;
                }
                return true;
            });

            // The schema's defaults that depend on other fields (../dsp/engine/NOTES.md, Zone).
            if (! hasAnchor)
                z.anchor = z.start;
            if (! hasLoopStart)
                z.loop.start = z.start;
        }

        bool readOptionalFrame (Ctx& c, const juce::String& key, std::int64_t& out)
        {
            if (in.peek() == Type::null)
            {
                in.readNull();
                out = endOfSample;
                accepted (c, key);
                return true;
            }

            return readInt64 (c, key, out);
        }

        void readFlex (FlexSettings& f, const juce::String& path)
        {
            Ctx c { f.unknown, {}, path };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "enabled") readBool (c, key, f.enabled);
                else if (key == "type") readEnum (c, key, f.type, flexTypeNames);
                else if (key == "mode") readEnum (c, key, f.mode, flexModeNames);
                else if (key == "speed") readFloat (c, key, f.speed);
                else if (key == "tempo") readDouble (c, key, f.tempo);
                else if (key == "tempoSource") readEnum (c, key, f.tempoSource, tempoSourceNames);
                else if (key == "beats") readDouble (c, key, f.beats);
                else if (key == "rendered") readOptionalString (c, key, f.renderedSampleId);
                else if (key == "renderedLength") readInt64 (c, key, f.renderedLength);
                else return false;
                return true;
            });
        }

        void readSlot (MatrixSlot& m, const juce::String& where)
        {
            Ctx c { m.unknown, {}, where };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "id") readString (c, key, m.id);
                else if (key == "bypass") readBool (c, key, m.bypass);
                else if (key == "scope")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        m.scopeGroupId = {};
                        accepted (c, key);
                    }
                    else
                    {
                        readChild (c, key, [&] (Ctx& o, const juce::String& k)
                        {
                            if (k != "group")
                                return false;
                            readString (o, k, m.scopeGroupId);
                            return true;
                        });
                    }
                }
                else if (key == "source")
                {
                    SourceNumbers numbers;
                    const auto ok = readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "id") readSource (o, k, m.source.source);
                        else if (k == "cc" || k == "index") readSourceNumber (o, k, numbers);
                        else if (k == "invert") readBool (o, k, m.source.invert);
                        else if (k == "curve")
                        {
                            readChild (o, k, [&] (Ctx& co, const juce::String& ck)
                            {
                                if (ck == "preset") readEnum (co, ck, m.source.curve, curvePresetNames);
                                else if (ck == "points") readBreakpoints (co, ck, m.source.points);
                                else return false;
                                return true;
                            });
                        }
                        else return false;
                        return true;
                    });

                    if (ok)
                    {
                        Ctx o { m.unknown, key, pathOf (c, key) };
                        resolveSourceNumber (o, sourceKind (m.source.source), numbers, m.source.number);
                    }
                }
                else if (key == "via")
                {
                    if (in.peek() == Type::null)
                    {
                        in.readNull();
                        m.via = {};
                        accepted (c, key);
                    }
                    else
                    {
                        SourceNumbers numbers;
                        const auto ok = readChild (c, key, [&] (Ctx& o, const juce::String& k)
                        {
                            if (k == "id") readSource (o, k, m.via.source);
                            else if (k == "cc" || k == "index") readSourceNumber (o, k, numbers);
                            else if (k == "invert") readBool (o, k, m.via.invert);
                            else return false;
                            return true;
                        });

                        if (ok)
                        {
                            Ctx o { m.unknown, key, pathOf (c, key) };
                            resolveSourceNumber (o, sourceKind (m.via.source), numbers, m.via.number);
                        }
                    }
                }
                else if (key == "target")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k != "id")
                            return false;
                        if (const auto t = readName (o, k, lookupTarget))
                            m.target = (ModTarget) *t;
                        return true;
                    });
                }
                else if (key == "amount") readFloat (c, key, m.amount);
                else if (key == "amountAtViaMin") readFloat (c, key, m.amountAtViaMin);
                else return false;
                return true;
            });
        }

        static int sourceKind (ModSource s) noexcept
        {
            return s == ModSource::cc ? 1 : s == ModSource::macro ? 2 : 0;
        }

        void readSource (Ctx& o, const juce::String& key, ModSource& out)
        {
            if (const auto s = readName (o, key, lookupSource))
                out = (ModSource) *s;
        }

        void readMacros (Ctx& c, Instrument& instrument)
        {
            const juce::String key ("macros");

            if (in.peek() != Type::array)
                return keepWrongType (c, key, "an array");

            accepted (c, key);
            in.enterArray();

            for (int index = 0; in.nextItem(); ++index)
            {
                const auto where = "macros[" + juce::String (index) + "]";

                if (index >= numMacros || in.peek() != Type::object)
                {
                    in.skip();
                    note (Severity::error, "droppedItem", key, where, index >= numMacros ? "more than 8 macros; dropped"
                                                                                       : "an item that is not an object; dropped");
                    continue;
                }

                Ctx o { c.bag, "macros." + juce::String (index), where };
                readMembers (o, [&] (const juce::String& k)
                {
                    if (k != "name")
                        return false;
                    readString (o, k, instrument.macroNames[(size_t) index]);
                    return true;
                });
            }
        }

        void readQuick (QuickSettings& q)
        {
            Ctx c { q.unknown, {}, "quick" };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "mode") readEnum (c, key, q.mode, quickModeNames);
                else if (key == "classic") readChild (c, key, [&] (Ctx& o, const juce::String& k)
                {
                    if (k != "zones")
                        return false;
                    keepPreserved (o, k);
                    return true;
                });
                else if (key == "oneShot") readChild (c, key, [] (Ctx&, const juce::String&) { return false; });
                else if (key == "slice")
                {
                    auto& s = q.slice;
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "method") readEnum (o, k, s.method, sliceMethodNames);
                        else if (k == "sensitivity") readFloat (o, k, s.sensitivity);
                        else if (k == "divisions") readInt (o, k, s.divisions);
                        else if (k == "beatDivision") readNoteValue (o, k, s.beatDivision);
                        else if (k == "startKey") readInt (o, k, s.startKey);
                        else if (k == "keyMode") readEnum (o, k, s.keyMode, sliceKeyModeNames);
                        else if (k == "playMode") readEnum (o, k, s.playMode, slicePlayModeNames);
                        else if (k == "fadeIn") readFloat (o, k, s.fadeIn);
                        else if (k == "fadeOut") readFloat (o, k, s.fadeOut);
                        else if (k == "zones") keepPreserved (o, k);
                        else return false;
                        return true;
                    });
                }
                else if (key == "record")
                {
                    auto& r = q.record;
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "start") readEnum (o, k, r.start, recordStartNames);
                        else if (k == "threshold") readFloat (o, k, r.thresholdDb);
                        else if (k == "maxSeconds") readFloat (o, k, r.maxSeconds);
                        else return false;
                        return true;
                    });
                }
                else return false;
                return true;
            });
        }

        void readUi (InstrumentUi& u)
        {
            Ctx c { u.unknown, {}, "ui" };

            readMembers (c, [&] (const juce::String& key)
            {
                if (key == "view") readEnum (c, key, u.view, viewNames);
                else if (key == "scope")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "kind") readEnum (o, k, u.scope, scopeKindNames);
                        else if (k == "id") readOptionalString (o, k, u.scopeId);
                        else return false;
                        return true;
                    });
                }
                else if (key == "selection")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "groups") readStrings (o, k, u.selectedGroups);
                        else if (k == "zones") readStrings (o, k, u.selectedZones);
                        else return false;
                        return true;
                    });
                }
                else if (key == "map")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "keyLo") readInt (o, k, u.mapKeyLo);
                        else if (k == "keyHi") readInt (o, k, u.mapKeyHi);
                        else if (k == "velocityZoom") readFloat (o, k, u.mapVelocityZoom);
                        else return false;
                        return true;
                    });
                }
                else if (key == "wave")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "zone") readOptionalString (o, k, u.waveZoneId);
                        else if (k == "start") readInt64 (o, k, u.waveStart);
                        else if (k == "end") readInt64 (o, k, u.waveEnd);
                        else return false;
                        return true;
                    });
                }
                else if (key == "mod")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k != "slot")
                            return false;
                        readOptionalString (o, k, u.modSlotId);
                        return true;
                    });
                }
                else if (key == "sidebar")
                {
                    readChild (c, key, [&] (Ctx& o, const juce::String& k)
                    {
                        if (k == "mode") readEnum (o, k, u.sidebar, sidebarModeNames);
                        else if (k == "open") readBool (o, k, u.sidebarOpen);
                        else return false;
                        return true;
                    });
                }
                else return false;
                return true;
            });
        }

    private:
        std::map<std::pair<juce::String, juce::String>, size_t> grouped;
    };

    Severity severityOf (const juce::String& code)
    {
        if (code == "clamped" || code == "reordered")
            return Severity::approximated;
        if (code == "idRedrawn")
            return Severity::info;
        return Severity::error;
    }

    DocumentRead refuse (DocumentRead read, const juce::String& why)
    {
        read.result = juce::Result::fail (why);
        read.instrument = {};
        return read;
    }
} // namespace

//==============================================================================
DocumentRead readDocument (const void* data, std::size_t size)
{
    DocumentRead read;
    read.report.format = "agate";

    if (size > maxDocumentBytes)
        return refuse (std::move (read), "the document is larger than 64 MiB; it is treated as damaged");

    auto* bytes = static_cast<const char*> (data);

    if (size >= 3 && (unsigned char) bytes[0] == 0xef && (unsigned char) bytes[1] == 0xbb && (unsigned char) bytes[2] == 0xbf)
    {
        bytes += 3;
        size -= 3;
    }

    DocumentReader reader (bytes, size, read.report);

    if (reader.in.peek() != Type::object)
        return refuse (std::move (read), reader.in.failed() ? "not JSON: " + reader.in.error() : "not an Agate instrument: the text is not a JSON object");

    reader.readInstrument (read.instrument);

    if (reader.in.failed())
        return refuse (std::move (read), "not valid JSON: " + reader.in.error());

    if (! reader.in.atEnd())
        return refuse (std::move (read), "not valid JSON: text after the document's end");

    if (! reader.format.has_value() || *reader.format != "agate")
        return refuse (std::move (read), "not an Agate instrument: \"format\" is not \"agate\"");

    if (! reader.hasVersion)
        reader.note (Severity::info, "missingVersion", "version", "version", "no schema version; read as version 1");

    const auto needs = reader.hasMinVersion ? reader.minVersion : std::max<std::int64_t> (reader.version, 1);

    if (needs > documentVersion)
        return refuse (std::move (read), "made with a newer Agate: this document needs reader version " + juce::String (needs)
                                             + ", this Agate reads version " + juce::String (documentVersion));

    if (reader.version > documentVersion)
        reader.note (Severity::info, "newerVersion", "version", "version",
                     "made with a newer Agate (schema " + juce::String (reader.version) + "); some settings are not shown and are kept as they are");

    // Re-drawn IDs follow from the text, so loading the same document twice gives the same instrument.
    juce::Random random ((juce::int64) xxh64 (bytes, size));
    engine::validate (read.instrument, [&] (const engine::ValidationIssue& issue)
                      { reader.note (severityOf (issue.code), issue.code.toRawUTF8(), issue.what, issue.where, issue.message); },
                      random);

    engine::assignHandles (read.instrument);

    for (const auto& g : read.instrument.groups)
        read.report.zones += (int) g.zones.size();
    read.report.groups = (int) read.instrument.groups.size();
    return read;
}

DocumentRead readDocument (const juce::String& text)
{
    return readDocument (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

DocumentRead readDocumentFile (const juce::File& file)
{
    DocumentRead read;
    read.report.format = "agate";
    read.report.file = file.getFullPathName();

    if (! file.existsAsFile())
        return refuse (std::move (read), "no such file: " + file.getFullPathName());

    if (file.getSize() > (juce::int64) maxDocumentBytes)
        return refuse (std::move (read), "the document is larger than 64 MiB; it is treated as damaged");

    juce::MemoryBlock bytes;
    if (! file.loadFileAsData (bytes))
        return refuse (std::move (read), "could not read " + file.getFullPathName());

    auto result = readDocument (bytes.getData(), bytes.getSize());
    result.report.file = read.report.file;
    return result;
}

std::string writeDocumentUtf8 (const engine::Instrument& instrument)
{
    return json::print (DocumentWriter (instrument).write());
}

juce::String writeDocument (const engine::Instrument& instrument)
{
    const auto text = writeDocumentUtf8 (instrument);
    return juce::String::fromUTF8 (text.data(), (int) text.size());
}

void stampGenerator (engine::Instrument& instrument)
{
    instrument.meta.generatorName = "Agate";
    instrument.meta.generatorVersion = AGATE_VERSION_STRING;
}

juce::Result writeDocumentFile (const engine::Instrument& instrument, const juce::File& file)
{
    const auto text = writeDocumentUtf8 (instrument);
    juce::TemporaryFile temporary (file);

    {
        juce::FileOutputStream out (temporary.getFile());

        if (! out.openedOk())
            return juce::Result::fail ("could not write " + temporary.getFile().getFullPathName());

        out.write (text.data(), text.size());
        out.flush();

        if (out.getStatus().failed())
            return out.getStatus();
    }

    if (! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("could not replace " + file.getFullPathName());

    return juce::Result::ok();
}

//==============================================================================
const juce::StringArray& globalIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a;
        for (auto name : globalNames)
            a.add (keyString (name));
        return a;
    }();

    return ids;
}

std::optional<float> globalValue (const engine::Globals& globals, const juce::String& parameterId)
{
    const auto index = globalIds().indexOf (parameterId);
    if (index < 0)
        return std::nullopt;

    if ((size_t) index == polyModeGlobal)
        return (float) globals.polyMode;

    auto copy = globals;
    return *globalField (copy, (size_t) index);
}

bool setGlobalValue (engine::Globals& globals, const juce::String& parameterId, float value)
{
    const auto index = globalIds().indexOf (parameterId);
    if (index < 0)
        return false;

    if ((size_t) index == polyModeGlobal)
        globals.polyMode = (engine::VoiceMode) juce::jlimit (0, (int) voiceModeNames.size() - 1, juce::roundToInt (value));
    else
        *globalField (globals, (size_t) index) = value;

    return true;
}

} // namespace agate::formats
