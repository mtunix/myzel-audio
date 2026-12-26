#include "formats/SfzImport.h"

#include "dsp/engine/InstrumentModel.h"
#include "dsp/stream/HeldLength.h"
#include "formats/Fingerprint.h"
#include "formats/Json.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>

namespace agate::formats
{

using namespace engine;

namespace
{
    using sfz::Definition;
    using sfz::Parsed;
    using Severity = ReportItem::Severity;

    //==============================================================================
    // What an opcode is, after the filter-2 prefix and digits are taken out of its name.
    enum class K
    {
        unknown, unsupported, ignored, used,
        sample, key, lokey, hikey, lovel, hivel, pitchKeycenter, transpose, tune, pitchKeytrack,
        volume, amplitude, pan, width, position, ampKeytrack, ampKeycenter, ampVeltrack, ampVelcurve,
        offset, offsetRandom, offsetMode, end, count, direction,
        loopMode, loopType, loopStart, loopEnd, loopCrossfade,
        trigger, rtDecay, rtDecayN, rtDead,
        seqLength, seqPosition, loRand, hiRand,
        swLokey, swHikey, swLast, swLolast, swHilast, swDown, swUp, swPrevious, swDefault, swLabel,
        loChan, hiChan, loCc, hiCc, loBend, hiBend, loBpm, hiBpm, onCc,
        xfin, xfout, xfCurve,
        chokeGroup, offBy, offMode, offTime, polyphony, notePolyphony, noteSelfmask, output,
        egStage, egShape, egVel2, egDepth, egVel2Depth,
        lfoFreq, lfoDepth, lfoDelay, lfoFade, lfoDepthCc, lfoFreqCc,
        cutoff, resonance, filType, filKeytrack, filKeycenter, filVeltrack,
        bendUp, bendDown,
        ccMod, ccCurve, ccSmooth,
        setCc, setHdcc, labelCc
    };

    // CC modulation targets (K::ccMod, K::ccCurve, K::ccSmooth): `a` of the entry.
    enum CcTarget { ccAmplitude, ccVolume, ccPan, ccPitch, ccCutoff, ccResonance, ccOffset, ccEnvStage };

    // Envelope stages as SFZ names them (`b` of egStage, egVel2, and ccEnvStage).
    enum Stage { stDelay, stStart, stAttack, stHold, stDecay, stSustain, stRelease, numStages };
    constexpr const char* stageNames[] { "delay", "start", "attack", "hold", "decay", "sustain", "release" };

    struct Entry
    {
        K kind = K::unknown;
        int a = 0, b = 0;
    };

    using EntryMap = std::unordered_map<std::string, Entry>;

    const EntryMap& entries()
    {
        static const EntryMap map = []
        {
            EntryMap m;
            auto add = [&m] (std::string name, K kind, int a = 0, int b = 0) { m[std::move (name)] = { kind, a, b }; };

            add ("sample", K::sample);
            add ("key", K::key);
            add ("lokey", K::lokey);
            add ("hikey", K::hikey);
            add ("lovel", K::lovel);
            add ("hivel", K::hivel);
            add ("pitch_keycenter", K::pitchKeycenter);
            add ("transpose", K::transpose);
            for (auto* n : { "tune", "pitch", "group_tune", "master_tune", "global_tune" })
                add (n, K::tune);
            add ("pitch_keytrack", K::pitchKeytrack);
            for (auto* n : { "volume", "group_volume", "master_volume", "global_volume", "gain" })
                add (n, K::volume);
            for (auto* n : { "amplitude", "group_amplitude", "master_amplitude", "global_amplitude" })
                add (n, K::amplitude);
            add ("pan", K::pan);
            add ("width", K::width);
            add ("position", K::position);
            add ("amp_keytrack", K::ampKeytrack);
            add ("amp_keycenter", K::ampKeycenter);
            add ("amp_veltrack", K::ampVeltrack);
            add ("amp_velcurve_N", K::ampVelcurve);
            add ("offset", K::offset);
            add ("offset_random", K::offsetRandom);
            add ("offset_mode", K::offsetMode);
            add ("end", K::end);
            add ("count", K::count);
            add ("direction", K::direction);
            add ("loop_mode", K::loopMode);
            add ("loopmode", K::loopMode);
            add ("loop_type", K::loopType);
            add ("looptype", K::loopType);
            add ("loop_start", K::loopStart);
            add ("loopstart", K::loopStart);
            add ("loop_end", K::loopEnd);
            add ("loopend", K::loopEnd);
            add ("loop_crossfade", K::loopCrossfade);
            add ("trigger", K::trigger);
            add ("rt_decay", K::rtDecay);
            add ("rt_decayN", K::rtDecayN);
            add ("rt_dead", K::rtDead);
            add ("seq_length", K::seqLength);
            add ("seq_position", K::seqPosition);
            add ("lorand", K::loRand);
            add ("hirand", K::hiRand);
            add ("sw_lokey", K::swLokey);
            add ("sw_hikey", K::swHikey);
            add ("sw_last", K::swLast);
            add ("sw_lolast", K::swLolast);
            add ("sw_hilast", K::swHilast);
            add ("sw_down", K::swDown);
            add ("sw_up", K::swUp);
            add ("sw_previous", K::swPrevious);
            add ("sw_default", K::swDefault);
            add ("sw_label", K::swLabel);
            add ("lochan", K::loChan);
            add ("hichan", K::hiChan);
            add ("loccN", K::loCc);
            add ("hiccN", K::hiCc);
            add ("lobend", K::loBend);
            add ("hibend", K::hiBend);
            add ("lobpm", K::loBpm);
            add ("hibpm", K::hiBpm);
            add ("on_loccN", K::onCc);
            add ("on_hiccN", K::onCc);

            // xfin/xfout: a = 0 key, 1 velocity, 2 CC; b = 0 lo, 1 hi.
            add ("xfin_lokey", K::xfin, 0, 0);
            add ("xfin_hikey", K::xfin, 0, 1);
            add ("xfin_lovel", K::xfin, 1, 0);
            add ("xfin_hivel", K::xfin, 1, 1);
            add ("xfin_loccN", K::xfin, 2, 0);
            add ("xfin_hiccN", K::xfin, 2, 1);
            add ("xfout_lokey", K::xfout, 0, 0);
            add ("xfout_hikey", K::xfout, 0, 1);
            add ("xfout_lovel", K::xfout, 1, 0);
            add ("xfout_hivel", K::xfout, 1, 1);
            add ("xfout_loccN", K::xfout, 2, 0);
            add ("xfout_hiccN", K::xfout, 2, 1);
            add ("xf_keycurve", K::xfCurve, 0);
            add ("xf_velcurve", K::xfCurve, 1);
            add ("xf_cccurve", K::xfCurve, 2);

            add ("group", K::chokeGroup);
            add ("polyphony_group", K::chokeGroup);
            add ("off_by", K::offBy);
            add ("offby", K::offBy);
            add ("off_mode", K::offMode);
            add ("off_time", K::offTime);
            add ("polyphony", K::polyphony);
            add ("note_polyphony", K::notePolyphony);
            add ("note_selfmask", K::noteSelfmask);
            add ("output", K::output);

            static constexpr const char* egs[] { "ampeg", "fileg", "pitcheg" };
            for (int e = 0; e < 3; ++e)
            {
                const std::string p = egs[e];
                for (int s = 0; s < numStages; ++s)
                {
                    add (p + "_" + stageNames[s], K::egStage, e, s);
                    add (p + "_velN" + stageNames[s], K::egVel2, e, s);
                    if (e == 0)
                    {
                        add (p + "_" + stageNames[s] + "ccN", K::ccMod, ccEnvStage, s);
                        add (p + "_" + stageNames[s] + "_onccN", K::ccMod, ccEnvStage, s);
                        add (p + "_" + stageNames[s] + "_curveccN", K::ccCurve, ccEnvStage, s);
                    }
                }
                for (int s : { stAttack, stDecay, stRelease })
                    add (p + "_" + stageNames[s] + "_shape", K::egShape, e, s);
                if (e > 0)
                {
                    add (p + "_depth", K::egDepth, e);
                    add (p + "_velNdepth", K::egVel2Depth, e);
                }
            }

            static constexpr const char* lfos[] { "fillfo", "pitchlfo", "amplfo" };
            for (int l = 0; l < 3; ++l)
            {
                const std::string p = lfos[l];
                add (p + "_freq", K::lfoFreq, l);
                add (p + "_depth", K::lfoDepth, l);
                add (p + "_delay", K::lfoDelay, l);
                add (p + "_fade", K::lfoFade, l);
                add (p + "_depthccN", K::lfoDepthCc, l);
                add (p + "_depth_onccN", K::lfoDepthCc, l);
                add (p + "_freqccN", K::lfoFreqCc, l);
                add (p + "_freq_onccN", K::lfoFreqCc, l);
            }

            add ("cutoff", K::cutoff);
            add ("resonance", K::resonance);
            add ("fil_type", K::filType);
            add ("filtype", K::filType);
            add ("fil_keytrack", K::filKeytrack);
            add ("fil_keycenter", K::filKeycenter);
            add ("fil_veltrack", K::filVeltrack);
            add ("bend_up", K::bendUp);
            add ("bendup", K::bendUp);
            add ("bend_down", K::bendDown);
            add ("benddown", K::bendDown);

            const std::pair<const char*, CcTarget> ccTargets[] {
                { "amplitude", ccAmplitude }, { "volume", ccVolume }, { "gain", ccVolume }, { "pan", ccPan },
                { "pitch", ccPitch }, { "tune", ccPitch }, { "cutoff", ccCutoff }, { "resonance", ccResonance },
                { "offset", ccOffset } };
            for (const auto& [name, target] : ccTargets)
            {
                const std::string p = name;
                add (p + "_onccN", K::ccMod, target);
                add (p + "_ccN", K::ccMod, target);
                add (p + "_curveccN", K::ccCurve, target);
                add (p + "_smoothccN", K::ccSmooth, target);
                add (p + "_stepccN", K::ccSmooth, target);
            }

            add ("set_ccN", K::setCc);
            add ("set_hdccN", K::setHdcc);
            add ("label_ccN", K::labelCc);

            for (auto* n : { "group_label", "master_label", "global_label" })
                add (n, K::used);
            for (auto* n : { "region_label", "label_keyN", "sample_quality", "image", "md5", "define", "note_offset",
                             "octave_offset", "default_path", "sw_note_offset", "sw_octave_offset" })
                add (n, K::ignored);
            return m;
        }();
        return map;
    }

    struct SpecName
    {
        const char* name;
        const char* canonical;
    };

    constexpr SpecName specNames[] {
       #include "formats/SfzSpecOpcodes.inc"
    };

    const std::unordered_map<std::string, std::string>& specTable()
    {
        static const auto table = []
        {
            std::unordered_map<std::string, std::string> t;
            for (const auto& s : specNames)
                t.emplace (s.name, s.canonical);
            return t;
        }();
        return table;
    }

    struct Classified
    {
        Entry entry;
        int filter = 0;                     // 0 the first filter, 1 the second (cutoff2, fil2_*)
        std::vector<long long> digits;
        std::string what;                   // the report's name: digits as N
    };

    Classified classify (const std::string& raw)
    {
        Classified c;
        std::string name = raw;

        for (const auto* prefix : { "cutoff2", "resonance2", "fil2_" })
        {
            const std::string p = prefix;
            if (name.compare (0, p.size(), p) == 0 && (p.back() == '_' || name.size() == p.size() || name[p.size()] == '_'))
            {
                c.filter = 1;
                name = p == "fil2_" ? "fil_" + name.substr (p.size()) : p.substr (0, p.size() - 1) + name.substr (p.size());
                break;
            }
        }

        const auto pattern = sfz::normalise (name, &c.digits);
        c.what = c.filter == 1 ? sfz::normalise (raw) : pattern;
        if (c.filter == 1)
        {
            // Keep the filter's 2 in the report's name: cutoff2_onccN, fil2_type.
            c.what = raw.substr (0, raw.find_first_of ("0123456789") + 1) + sfz::normalise (raw.substr (raw.find_first_of ("0123456789") + 1));
        }

        const auto& map = entries();
        if (const auto it = map.find (pattern); it != map.end())
        {
            c.entry = it->second;
            return c;
        }

        const auto& spec = specTable();
        if (const auto it = spec.find (pattern); it != spec.end())
        {
            if (it->second != pattern)
                if (const auto canon = map.find (it->second); canon != map.end())
                {
                    c.entry = canon->second;
                    return c;
                }

            c.entry.kind = name.rfind ("hint_", 0) == 0 || name.rfind ("load_", 0) == 0 ? K::ignored : K::unsupported;
            return c;
        }

        c.entry.kind = name.rfind ("hint_", 0) == 0 ? K::ignored : K::unknown;
        return c;
    }

    //==============================================================================
    /** The report, grouped by (code, what); counts distinct occurrences (a definition or a line of text). */
    class Collector
    {
    public:
        explicit Collector (const Parsed& p) : parsed (p) {}

        void definition (Severity s, const juce::String& code, const juce::String& what, int def, const juce::String& message)
        {
            const auto& d = parsed.definitions[(size_t) def];
            add (s, code, what, (long long) def, d.file, d.line, message);
        }

        void text (Severity s, const juce::String& code, const juce::String& what, int file, int line, const juce::String& message)
        {
            add (s, code, what, (1LL << 40) + ((long long) file << 22) + line, file, line, message);
        }

        void region (Severity s, const juce::String& code, const juce::String& what, int regionIndex, const juce::String& message)
        {
            const auto& r = parsed.regions[(size_t) regionIndex];
            add (s, code, what, (2LL << 40) + regionIndex, r.file, r.line, message);
        }

        void global (Severity s, const juce::String& code, const juce::String& what, long long id, const juce::String& message)
        {
            add (s, code, what, (3LL << 40) + id, 0, 0, message);
        }

        std::vector<ReportItem> items() const
        {
            std::vector<ReportItem> out;
            out.reserve (entries.size());
            for (const auto& e : entries)
            {
                auto item = e.item;
                item.count = (int) std::min<size_t> (e.seen.size(), (size_t) std::numeric_limits<int>::max());
                out.push_back (item);
            }
            return out;
        }

    private:
        struct Grouped
        {
            ReportItem item;
            std::set<long long> seen;
        };

        const Parsed& parsed;
        std::vector<Grouped> entries;
        std::map<std::pair<juce::String, juce::String>, size_t> index;

        void add (Severity s, const juce::String& code, const juce::String& what, long long id, int file, int line, const juce::String& message)
        {
            const auto key = std::make_pair (code, what);
            auto it = index.find (key);
            if (it == index.end())
            {
                ReportItem item;
                item.severity = s;
                item.code = code;
                item.what = what;
                item.where = line > 0 ? parsed.files[(size_t) file] + ":" + juce::String (line) : parsed.files[0];
                item.message = message;
                it = index.emplace (key, entries.size()).first;
                entries.push_back ({ item, {} });
            }
            entries[it->second].seen.insert (id);
        }
    };

    //==============================================================================
    struct SlotRequest
    {
        ModSource source = ModSource::none;
        int number = 0;
        bool invert = false;
        Breakpoints points;
        ModSource via = ModSource::none;
        int viaNumber = 0;
        ModTarget target = ModTarget::none;
        float amount = 0.0f, amountAtViaMin = 0.0f;

        bool operator== (const SlotRequest&) const = default;
    };

    struct GroupPart
    {
        int scope = 0;
        Rules rules;
        long long chokeNumber = 0, offBy = 0;
        float chokeFade = 0.006f;
        bool chokeRelease = false;
        int voiceLimit = 0, notePolyphony = 0;
        bool selfMask = true;
        CrossfadeCurve xfCurve = CrossfadeCurve::equalPower;
        CrossfadeSource xfSource = CrossfadeSource::velocity;
        int xfNumber = 0;
        std::vector<SlotRequest> slots;
        juce::String swLabel;

        bool operator== (const GroupPart&) const = default;
    };

    struct Env
    {
        std::array<float, numStages> stage {};          // seconds; sustain 0…1
        std::array<float, 3> curve { 0.0f, 1.0f, 1.0f }; // attack, decay, release
        std::array<int, 3> curveDef { -1, -1, -1 };
        bool used = false;
    };

    struct Filter
    {
        bool on = false;
        FilterMode mode = FilterMode::lowpass;
        bool slope24 = false;
        float cutoffHz = 20000.0f, resonance = 0.0f, keyTrack = 0.0f;
        int keyCenter = 60;
        int typeDef = -1, keyTrackDef = -1, keyCenterDef = -1;
    };

    struct Lfo
    {
        float freq = 0.0f, delay = 0.0f, fade = 0.0f;
        int def = -1;
    };

    struct Mapped
    {
        bool keep = true;
        int region = 0;
        Zone zone;
        juce::String samplePath;            // `/`-separated, relative to the .sfz's folder unless absolute
        GroupPart part;
        std::array<Env, 3> env;
        std::array<Filter, 2> filter;
        std::array<Lfo, 3> lfo;
        VelocityCurve velocity;
        int velocityDef = -1;
        int bendUp = 2, bendDown = 2, bendDef = -1;
        std::optional<int> swLo, swHi, swDefault;
        std::vector<std::pair<int, int>> pitchDefs;     // definitions whose sum is the pitch offset
    };

    //==============================================================================
    float dbFromPercent (double percent) { return percent <= 0.0 ? silenceDb : (float) (20.0 * std::log10 (percent / 100.0)); }

    Breakpoints compress (const Breakpoints& in)
    {
        if (in.size() <= 2)
            return in;

        Breakpoints out { in.front() };
        for (size_t i = 1; i + 1 < in.size(); ++i)
        {
            const auto& a = out.back();
            const auto& b = in[i];
            const auto& c = in[i + 1];
            const auto t = (b.first - a.first) / (c.first - a.first);
            if (std::abs (a.second + t * (c.second - a.second) - b.second) > 1.0e-6f)
                out.push_back (b);
        }
        out.push_back (in.back());
        return out;
    }

    Breakpoints curvePoints (const std::array<float, 128>& values)
    {
        Breakpoints p;
        p.reserve (128);
        for (int x = 0; x < 128; ++x)
            p.emplace_back ((float) x, std::clamp (values[(size_t) x], -1.0f, 1.0f));
        auto c = compress (p);
        if (c.size() == 2 && juce::exactlyEqual (c[0].second, 0.0f) && juce::exactlyEqual (c[1].second, 1.0f))
            return {};      // the identity: no points
        return c;
    }

    VelocityCurve velocityCurveOf (double track, const std::map<int, float>& points)
    {
        VelocityCurve curve;
        if (points.empty() && juce::exactlyEqual (track, 1.0))
            return curve;   // square: (v/127)², SFZ's default (amp_veltrack page)

        auto all = points;
        all.emplace (0, 0.0f);
        all.emplace (127, 1.0f);
        auto c = [&] (int v) -> double
        {
            if (points.empty())
                return std::pow (v / 127.0, 2.0);
            auto hi = all.lower_bound (v);
            if (hi->first == v)
                return hi->second;
            auto lo = std::prev (hi);
            return lo->second + (hi->second - lo->second) * (double) (v - lo->first) / (double) (hi->first - lo->first);
        };

        Breakpoints p;
        p.reserve (127);
        for (int v = 1; v <= 127; ++v)
            p.emplace_back ((float) v, (float) (1.0 - track * (1.0 - c (v))));
        curve.points = compress (p);
        return curve;
    }

    std::string slotKey (const SlotRequest& s)
    {
        std::string k = std::to_string ((int) s.source) + "," + std::to_string (s.number) + "," + (s.invert ? "i" : "") + ","
                      + std::to_string ((int) s.via) + "," + std::to_string (s.viaNumber) + "," + std::to_string ((int) s.target) + ","
                      + json::formatFloat (s.amount) + "," + json::formatFloat (s.amountAtViaMin);
        for (const auto& [x, y] : s.points)
            k += ";" + json::formatFloat (x) + ":" + json::formatFloat (y);
        return k;
    }

    std::string partKey (const GroupPart& g)
    {
        std::string k = std::to_string (g.scope);
        const auto& r = g.rules;
        auto range = [&k] (const auto& opt) { if (opt) k += "|" + json::formatDouble ((double) opt->lo) + "-" + json::formatDouble ((double) opt->hi); else k += "|"; };
        if (r.keySwitch)
            k += "|ks" + std::to_string (r.keySwitch->lo) + "-" + std::to_string (r.keySwitch->hi) + "m" + std::to_string ((int) r.keySwitch->mode);
        else
            k += "|";
        for (const auto& cc : r.cc)
            k += "|cc" + std::to_string (cc.cc) + ":" + std::to_string (cc.lo) + "-" + std::to_string (cc.hi);
        k += "#";
        range (r.channel);
        range (r.bend);
        range (r.tempo);
        k += "|t" + std::to_string ((int) r.trigger) + (r.releaseIgnoresSustain ? "i" : "") + json::formatFloat (r.releaseDecay);
        k += "|c" + std::to_string (g.chokeNumber) + "," + std::to_string (g.offBy) + "," + json::formatFloat (g.chokeFade) + (g.chokeRelease ? "r" : "");
        k += "|v" + std::to_string (g.voiceLimit) + "," + std::to_string (g.notePolyphony) + (g.selfMask ? "s" : "");
        k += "|x" + std::to_string ((int) g.xfCurve) + "," + std::to_string ((int) g.xfSource) + "," + std::to_string (g.xfNumber);
        for (const auto& s : g.slots)
            k += "|s" + slotKey (s);
        k += "|l" + g.swLabel.toStdString();
        return k;
    }

    //==============================================================================
    /** Maps one region; reports as it goes. */
    class RegionMapper
    {
    public:
        RegionMapper (const Parsed& p, Collector& c, const juce::File& folder,
                      const std::function<std::optional<SfzSampleHeader> (const juce::String&)>& headerOf)
            : parsed (p), report (c), sfzFolder (folder), header (headerOf)
        {
            classified.resize (parsed.definitions.size());
            done.resize (parsed.definitions.size(), false);
        }

        const Classified& classOf (int def)
        {
            if (! done[(size_t) def])
            {
                classified[(size_t) def] = classify (parsed.definitions[(size_t) def].name);
                done[(size_t) def] = true;
            }
            return classified[(size_t) def];
        }

        Mapped map (int regionIndex)
        {
            const auto& region = parsed.regions[(size_t) regionIndex];
            Mapped m;
            Values v;
            m.region = regionIndex;
            m.part.scope = region.scope;

            for (auto def : region.definitions)
                collect (def, v, m);

            finish (regionIndex, region, v, m);
            return m;
        }

    private:
        const Parsed& parsed;
        Collector& report;
        juce::File sfzFolder;
        const std::function<std::optional<SfzSampleHeader> (const juce::String&)>& header;
        std::vector<Classified> classified;
        std::vector<bool> done;

        template <typename T>
        struct Opt
        {
            std::optional<T> value;
            int def = -1;
            void set (T x, int d) { value = x; def = d; }
            explicit operator bool() const noexcept { return value.has_value(); }
            const T& operator*() const { return *value; }
        };

        struct CcMod
        {
            int target = 0, stage = 0, filter = 0, cc = 0;
            float amount = 0.0f;
            int amountDef = -1, curve = 0, curveDef = -1;
            bool hasAmount = false;
        };

        struct Values
        {
            Opt<juce::String> sample;
            Opt<int> key, lokey, hikey, lovel, hivel, keycenter;
            bool keycenterFromSample = false;
            int keycenterDef = -1;
            double tuneCents = 0.0, transpose = 0.0, keytrack = 100.0;
            double volumeDb = 0.0;
            double pan = 0.0;
            Opt<double> width, position;
            double ampKeytrack = 0.0;
            Opt<int> ampKeycenter;
            double ampVeltrack = 100.0;
            int velDef = -1;
            std::map<int, float> velPoints;
            Opt<double> offset, offsetRandom, end;
            Opt<juce::String> offsetMode;
            Opt<long long> count;
            Opt<juce::String> direction, loopMode, loopType;
            Opt<double> loopStart, loopEnd, loopCrossfade;
            Opt<juce::String> trigger;
            Opt<double> rtDecay, rtDecay1;
            Opt<juce::String> rtDead;
            Opt<int> seqLength, seqPosition;
            Opt<double> loRand, hiRand;
            Opt<int> swLo, swHi, swLast, swLolast, swHilast, swDown, swUp, swPrevious, swDefault;
            Opt<juce::String> swLabel;
            Opt<int> loChan, hiChan;
            std::map<int, std::pair<Opt<int>, Opt<int>>> ccRanges;
            Opt<double> loBend, hiBend, loBpm, hiBpm;
            std::array<std::array<Opt<int>, 2>, 2> xfin {}, xfout {};      // [key, vel][lo, hi]
            std::map<int, std::array<std::array<Opt<int>, 2>, 2>> xfCc;   // cc → [in, out][lo, hi]
            std::array<Opt<juce::String>, 3> xfCurve;
            Opt<long long> group, offBy;
            Opt<juce::String> offMode;
            Opt<double> offTime;
            Opt<int> polyphony, notePolyphony;
            Opt<juce::String> selfMask;
            Opt<int> output;
            std::array<std::array<Opt<double>, numStages>, 3> eg {};
            std::array<std::array<Opt<double>, numStages>, 3> egVel2 {};
            std::array<std::array<Opt<double>, 3>, 3> egShape {};
            std::array<Opt<double>, 3> egDepth, egVel2Depth;
            std::array<Opt<double>, 3> lfoFreq, lfoDepth, lfoDelay, lfoFade;
            std::array<std::map<int, Opt<double>>, 3> lfoDepthCc, lfoFreqCc;
            std::array<Opt<double>, 2> cutoff, resonance, filKeytrack, filVeltrack;
            std::array<Opt<juce::String>, 2> filType;
            std::array<Opt<int>, 2> filKeycenter;
            Opt<double> bendUp, bendDown;
            std::map<std::tuple<int, int, int, int>, CcMod> ccMods;     // (target, stage, filter, cc)
            std::vector<int> smoothDefs;
            bool dropped = false;
        };

        juce::String value (int def) const { return sfz::toString (parsed.definitions[(size_t) def].value); }
        const std::string& raw (int def) const { return parsed.definitions[(size_t) def].value; }

        std::optional<double> number (int def, const Classified& c)
        {
            const auto n = sfz::parseNumber (raw (def));
            if (! n)
                report.definition (Severity::error, "unknownValue", juce::String (c.what), def, "not a number; ignored");
            return n;
        }

        std::optional<int> keyValue (int def, const Classified& c)
        {
            const auto k = sfz::parseKey (raw (def));
            if (! k)
                report.definition (Severity::error, "unknownValue", juce::String (c.what), def, "not a key; ignored");
            return k;
        }

        void unsupported (int def, const juce::String& what, const juce::String& message)
        {
            report.definition (Severity::unsupported, "unsupported", what, def, message);
        }

        void approximated (int def, const juce::String& what, const juce::String& message)
        {
            report.definition (Severity::approximated, "approximated", what, def, message);
        }

        int digit (const Classified& c, size_t i) const
        {
            return i < c.digits.size() ? (int) std::clamp<long long> (c.digits[i], -1, 1000000) : 0;
        }

        void collect (int def, Values& v, Mapped& m)
        {
            const auto& c = classOf (def);
            const auto what = juce::String (c.what);
            const auto f = c.filter;

            auto num = [&] { return number (def, c); };
            auto setNum = [&] (Opt<double>& o) { if (const auto n = num()) o.set (*n, def); };
            auto setInt = [&] (Opt<int>& o) { if (const auto n = num()) o.set ((int) std::clamp (std::round (*n), -1.0e6, 1.0e6), def); };
            auto setKey = [&] (Opt<int>& o) { if (const auto k = keyValue (def, c)) o.set (*k, def); };
            auto setText = [&] (Opt<juce::String>& o) { o.set (value (def).trim(), def); };

            switch (c.entry.kind)
            {
                case K::unknown:
                    report.definition (Severity::unsupported, "unknownKey", what, def, "an opcode no SFZ player defines; ignored");
                    return;
                case K::unsupported:
                    unsupported (def, what, "not mapped in Agate v1; ignored");
                    return;
                case K::ignored:
                    report.definition (Severity::info, "ignored", what, def, "a player hint or label; not needed");
                    return;
                case K::used:
                case K::setCc:
                case K::setHdcc:
                case K::labelCc:
                    return;     // read from the control section and the scope's labels

                case K::sample:         v.sample.set (sfz::toString (raw (def)), def); return;
                case K::key:            setKey (v.key); return;
                case K::lokey:          setKey (v.lokey); return;
                case K::hikey:          setKey (v.hikey); return;
                case K::lovel:          setInt (v.lovel); return;
                case K::hivel:          setInt (v.hivel); return;
                case K::pitchKeycenter:
                    if (value (def).trim().equalsIgnoreCase ("sample"))
                    {
                        v.keycenterFromSample = true;
                        v.keycenterDef = def;
                        v.keycenter = {};
                    }
                    else
                    {
                        v.keycenterFromSample = false;
                        setKey (v.keycenter);
                    }
                    return;
                case K::transpose:      if (const auto n = num()) { v.transpose += *n; m.pitchDefs.emplace_back (def, 0); } return;
                case K::tune:           if (const auto n = num()) { v.tuneCents += *n; m.pitchDefs.emplace_back (def, 1); } return;
                case K::pitchKeytrack:  if (const auto n = num()) v.keytrack = *n; return;
                case K::volume:         if (const auto n = num()) v.volumeDb += *n; return;
                case K::amplitude:      if (const auto n = num()) v.volumeDb += dbFromPercent (*n); return;
                case K::pan:            if (const auto n = num()) v.pan += *n / 100.0; return;
                case K::width:          setNum (v.width); return;
                case K::position:       setNum (v.position); return;
                case K::ampKeytrack:    if (const auto n = num()) v.ampKeytrack = *n; return;
                case K::ampKeycenter:   setKey (v.ampKeycenter); return;
                case K::ampVeltrack:    if (const auto n = num()) { v.ampVeltrack = *n; v.velDef = def; } return;
                case K::ampVelcurve:
                    if (const auto n = num(); n && ! c.digits.empty() && c.digits[0] <= 127)
                    {
                        v.velPoints[digit (c, 0)] = (float) *n;
                        v.velDef = def;
                    }
                    return;
                case K::offset:         setNum (v.offset); return;
                case K::offsetRandom:   setNum (v.offsetRandom); return;
                case K::offsetMode:     setText (v.offsetMode); return;
                case K::end:            setNum (v.end); return;
                case K::count:          if (const auto n = num()) v.count.set ((long long) std::clamp (*n, -1.0, 1.0e12), def); return;
                case K::direction:      setText (v.direction); return;
                case K::loopMode:       setText (v.loopMode); return;
                case K::loopType:       setText (v.loopType); return;
                case K::loopStart:      setNum (v.loopStart); return;
                case K::loopEnd:        setNum (v.loopEnd); return;
                case K::loopCrossfade:  setNum (v.loopCrossfade); return;
                case K::trigger:        setText (v.trigger); return;
                case K::rtDecay:        setNum (v.rtDecay); return;
                case K::rtDecayN:
                    if (digit (c, 0) == 1)
                        setNum (v.rtDecay1);
                    approximated (def, what, "release decay segments: the first segment's rate is used");
                    return;
                case K::rtDead:         setText (v.rtDead); return;
                case K::seqLength:      setInt (v.seqLength); return;
                case K::seqPosition:    setInt (v.seqPosition); return;
                case K::loRand:         setNum (v.loRand); return;
                case K::hiRand:         setNum (v.hiRand); return;
                case K::swLokey:        setKey (v.swLo); return;
                case K::swHikey:        setKey (v.swHi); return;
                case K::swLast:         setKey (v.swLast); return;
                case K::swLolast:       setKey (v.swLolast); return;
                case K::swHilast:       setKey (v.swHilast); return;
                case K::swDown:         setKey (v.swDown); return;
                case K::swUp:           setKey (v.swUp); return;
                case K::swPrevious:     setKey (v.swPrevious); return;
                case K::swDefault:      setKey (v.swDefault); return;
                case K::swLabel:        setText (v.swLabel); return;
                case K::loChan:         setInt (v.loChan); return;
                case K::hiChan:         setInt (v.hiChan); return;
                case K::loCc:           setInt (v.ccRanges[std::clamp (digit (c, 0), 0, 1000)].first); return;
                case K::hiCc:           setInt (v.ccRanges[std::clamp (digit (c, 0), 0, 1000)].second); return;
                case K::loBend:         setNum (v.loBend); return;
                case K::hiBend:         setNum (v.hiBend); return;
                case K::loBpm:          setNum (v.loBpm); return;
                case K::hiBpm:          setNum (v.hiBpm); return;
                case K::onCc:
                    unsupported (def, what, "CC-triggered regions are not played in Agate v1; the region is left out");
                    v.dropped = true;
                    return;
                case K::xfin:
                case K::xfout:
                {
                    const bool in = c.entry.kind == K::xfin;
                    if (c.entry.a == 2)
                    {
                        if (const auto n = num())
                            v.xfCc[std::clamp (digit (c, 0), 0, 1000)][in ? 0 : 1][(size_t) c.entry.b].set ((int) std::round (*n), def);
                    }
                    else
                    {
                        auto& slot = (in ? v.xfin : v.xfout)[(size_t) c.entry.a][(size_t) c.entry.b];
                        if (c.entry.a == 0)
                            setKey (slot);
                        else
                            setInt (slot);
                    }
                    return;
                }
                case K::xfCurve:        setText (v.xfCurve[(size_t) c.entry.a]); return;
                case K::chokeGroup:     if (const auto n = num()) v.group.set ((long long) std::clamp (*n, -4.0e9, 4.3e9), def); return;
                case K::offBy:          if (const auto n = num()) v.offBy.set ((long long) std::clamp (*n, -4.0e9, 4.3e9), def); return;
                case K::offMode:        setText (v.offMode); return;
                case K::offTime:        setNum (v.offTime); return;
                case K::polyphony:      setInt (v.polyphony); return;
                case K::notePolyphony:  setInt (v.notePolyphony); return;
                case K::noteSelfmask:   setText (v.selfMask); return;
                case K::output:         setInt (v.output); return;
                case K::egStage:        setNum (v.eg[(size_t) c.entry.a][(size_t) c.entry.b]); m.env[(size_t) c.entry.a].used = true; return;
                case K::egVel2:         setNum (v.egVel2[(size_t) c.entry.a][(size_t) c.entry.b]); return;
                case K::egShape:
                {
                    const auto s = c.entry.b == stAttack ? 0 : c.entry.b == stDecay ? 1 : 2;
                    setNum (v.egShape[(size_t) c.entry.a][(size_t) s]);
                    return;
                }
                case K::egDepth:        setNum (v.egDepth[(size_t) c.entry.a]); m.env[(size_t) c.entry.a].used = true; return;
                case K::egVel2Depth:    setNum (v.egVel2Depth[(size_t) c.entry.a]); return;
                case K::lfoFreq:        setNum (v.lfoFreq[(size_t) c.entry.a]); return;
                case K::lfoDepth:       setNum (v.lfoDepth[(size_t) c.entry.a]); return;
                case K::lfoDelay:       setNum (v.lfoDelay[(size_t) c.entry.a]); return;
                case K::lfoFade:        setNum (v.lfoFade[(size_t) c.entry.a]); return;
                case K::lfoDepthCc:     setNum (v.lfoDepthCc[(size_t) c.entry.a][std::clamp (digit (c, 0), 0, 1000)]); return;
                case K::lfoFreqCc:      setNum (v.lfoFreqCc[(size_t) c.entry.a][std::clamp (digit (c, 0), 0, 1000)]); return;
                case K::cutoff:         setNum (v.cutoff[(size_t) f]); return;
                case K::resonance:      setNum (v.resonance[(size_t) f]); return;
                case K::filType:        setText (v.filType[(size_t) f]); return;
                case K::filKeytrack:    setNum (v.filKeytrack[(size_t) f]); return;
                case K::filKeycenter:   setKey (v.filKeycenter[(size_t) f]); return;
                case K::filVeltrack:    setNum (v.filVeltrack[(size_t) f]); return;
                case K::bendUp:         setNum (v.bendUp); return;
                case K::bendDown:       setNum (v.bendDown); return;
                case K::ccMod:
                case K::ccCurve:
                {
                    const auto cc = std::clamp (digit (c, c.digits.size() > 0 ? c.digits.size() - 1 : 0), 0, 1000);
                    auto& mod = v.ccMods[{ c.entry.a, c.entry.b, f, cc }];
                    mod.target = c.entry.a;
                    mod.stage = c.entry.b;
                    mod.filter = f;
                    mod.cc = cc;
                    if (const auto n = num())
                    {
                        if (c.entry.kind == K::ccMod)
                        {
                            mod.amount = (float) *n;
                            mod.amountDef = def;
                            mod.hasAmount = true;
                        }
                        else
                        {
                            mod.curve = (int) std::round (*n);
                            mod.curveDef = def;
                        }
                    }
                    return;
                }
                case K::ccSmooth:
                    approximated (def, what, "the engine smooths CCs its own way");
                    return;
            }
        }

        //==============================================================================
        std::optional<SfzSampleHeader> sampleHeader;
        bool headerRead = false;
        std::map<int, Breakpoints> curveCache;
        std::optional<std::pair<std::pair<double, std::map<int, float>>, VelocityCurve>> lastVelocity;

        const std::optional<SfzSampleHeader>& headerFor (const juce::String& path)
        {
            if (! headerRead)
            {
                sampleHeader = header (path);
                headerRead = true;
            }
            return sampleHeader;
        }

        static int clampKey (int k) { return std::clamp (k, 0, 127); }

        void finish (int regionIndex, const sfz::Region& region, Values& v, Mapped& m)
        {
            auto& z = m.zone;
            headerRead = false;
            sampleHeader.reset();

            if (v.dropped)
            {
                m.keep = false;
                return;
            }

            // The sample.
            const bool silentEnd = v.end && *v.end < 0.0;
            if (! v.sample)
            {
                report.region (Severity::unsupported, "dropped", "sample", regionIndex, "a region without a sample is left out");
                m.keep = false;
                return;
            }

            auto sampleText = (*v.sample).trim();
            if (sampleText.isEmpty())
            {
                report.region (Severity::unsupported, "dropped", "sample", regionIndex, "a region without a sample is left out");
                m.keep = false;
                return;
            }
            if (sampleText.startsWithChar ('*'))
            {
                const auto generator = sampleText.upToFirstOccurrenceOf (" ", false, false);
                const bool chokes = (v.group && *v.group != 0) || (v.offBy && *v.offBy != 0);
                if (generator == "*silence" && chokes)
                {
                    report.definition (Severity::approximated, "silentZone", "sample=*silence", v.sample.def,
                                       "kept as a zone with no sample, for its choke");
                }
                else
                {
                    unsupported (v.sample.def, "sample=" + generator, "Agate plays files, not generators; the region is left out");
                    m.keep = false;
                    return;
                }
            }
            else
            {
                auto path = juce::String (region.defaultPath) + sampleText.replaceCharacter ('\\', '/');
                m.samplePath = path;
            }

            if (silentEnd && m.samplePath.isNotEmpty())
            {
                report.definition (Severity::approximated, "silentZone", "end=-1", v.end.def, "kept as a zone with no sample, for its choke");
                m.samplePath = {};
            }

            const auto& hdr = m.samplePath.isNotEmpty() ? headerFor (m.samplePath) : sampleHeader;
            const double rate = hdr && hdr->info.rate > 0.0 ? hdr->info.rate : sfzAssumedRate;
            const auto frames = hdr ? std::optional<std::int64_t> (hdr->info.frames) : std::nullopt;

            // Keys and velocities; key-domain values move by note_offset and octave_offset.
            const auto shift = [&] (int k) { return k + region.keyOffset; };
            int lo = 0, hi = 127, root = 60;
            if (v.key)
                lo = hi = root = shift (*v.key);
            if (v.lokey)
                lo = shift (*v.lokey);
            if (v.hikey)
                hi = shift (*v.hikey);

            if (hi < 0 || lo > 127 || lo > hi)
            {
                report.region (Severity::unsupported, "dropped", "lokey/hikey", regionIndex, "a region with no key range plays no key; left out");
                m.keep = false;
                return;
            }

            if (v.keycenter)
                root = shift (*v.keycenter);
            else if (v.keycenterFromSample)
            {
                if (hdr)
                    root = hdr->unityNote.value_or (0);
                else
                {
                    root = 60;
                    approximated (v.keycenterDef, "pitch_keycenter=sample", "the sample was not read; root 60 assumed");
                }
            }

            z.keyLo = clampKey (lo);
            z.keyHi = clampKey (hi);
            z.velLo = std::clamp (v.lovel ? *v.lovel : 1, 1, 127);
            z.velHi = std::clamp (v.hivel ? *v.hivel : 127, 1, 127);

            // Crossfades: gain 0 at xfin_lo and below, 1 at xfin_hi; widths inside the range (../dsp/engine/NOTES.md, Crossfades).
            for (int axis = 0; axis < 2; ++axis)
            {
                auto& in = v.xfin[(size_t) axis];
                auto& out = v.xfout[(size_t) axis];
                auto& zLo = axis == 0 ? z.keyLo : z.velLo;
                auto& zHi = axis == 0 ? z.keyHi : z.velHi;
                auto& fadeIn = axis == 0 ? z.keyFadeIn : z.velFadeIn;
                auto& fadeOut = axis == 0 ? z.keyFadeOut : z.velFadeOut;
                const auto off = axis == 0 ? region.keyOffset : 0;
                const auto floor = axis == 0 ? 0 : 1;

                if (in[0] || in[1])
                {
                    const auto l = (in[0] ? *in[0] : 0) + off;
                    const auto h = (in[1] ? *in[1] : 0) + off;
                    if (h > l)
                    {
                        zLo = std::clamp (std::max (zLo, l + 1), floor, 127);
                        fadeIn = std::clamp (h - l - 1, 0, 127);
                    }
                }
                if (out[0] || out[1])
                {
                    const auto l = (out[0] ? *out[0] : 127) + off;
                    const auto h = (out[1] ? *out[1] : 127) + off;
                    if (h > l)
                    {
                        zHi = std::clamp (std::min (zHi, h - 1), floor, 127);
                        fadeOut = std::clamp (h - l - 1, 0, 127);
                    }
                }
            }

            if (! v.xfCc.empty())
            {
                const auto& [cc, ranges] = *v.xfCc.begin();
                m.part.xfSource = CrossfadeSource::cc;
                m.part.xfNumber = std::clamp (cc, 0, 127);
                if (z.velLo != 1 || z.velHi != 127 || z.velFadeIn != 0 || z.velFadeOut != 0)
                    approximated (ranges[0][0].def >= 0 ? ranges[0][0].def : ranges[0][1].def >= 0 ? ranges[0][1].def : ranges[1][0].def >= 0 ? ranges[1][0].def : ranges[1][1].def,
                                  "xfin_loccN", "a CC crossfade replaces the region's velocity range");
                z.velLo = 1;
                z.velHi = 127;
                z.velFadeIn = z.velFadeOut = 0;
                const auto& in = ranges[0];
                const auto& out = ranges[1];
                if (in[0] || in[1])
                {
                    const auto l = in[0] ? *in[0] : 0, h = in[1] ? *in[1] : 0;
                    if (h > l)
                    {
                        z.velLo = std::clamp (l + 1, 1, 127);
                        z.velFadeIn = std::clamp (h - l - 1, 0, 127);
                    }
                }
                if (out[0] || out[1])
                {
                    const auto l = out[0] ? *out[0] : 127, h = out[1] ? *out[1] : 127;
                    if (h > l)
                    {
                        z.velHi = std::clamp (h - 1, 1, 127);
                        z.velFadeOut = std::clamp (h - l - 1, 0, 127);
                    }
                }
                if (v.xfCc.size() > 1)
                    for (auto it = std::next (v.xfCc.begin()); it != v.xfCc.end(); ++it)
                        for (const auto& side : it->second)
                            for (const auto& o : side)
                                if (o.def >= 0)
                                    approximated (o.def, "xfin_loccN", "a group crossfades by one CC; the others are ignored");
            }

            {
                const auto curveText = v.xfCc.empty() ? (v.xfin[1][0] || v.xfin[1][1] || v.xfout[1][0] || v.xfout[1][1] ? v.xfCurve[1] : v.xfCurve[0]) : v.xfCurve[2];
                if (curveText)
                {
                    if (*curveText == "gain")
                        m.part.xfCurve = CrossfadeCurve::linearGain;
                    else if (*curveText != "power")
                        report.definition (Severity::unsupported, "unknownValue", "xf_curve=" + *curveText, curveText.def, "an unknown crossfade curve; power used");
                }
                for (int i = 0; i < 3; ++i)
                    if (v.xfCurve[(size_t) i] && v.xfCurve[(size_t) i].def != curveText.def && *v.xfCurve[(size_t) i] != (curveText ? *curveText : juce::String ("power")))
                        approximated (v.xfCurve[(size_t) i].def, "xf_keycurve", "a group has one crossfade curve; the one of its fades is used");
            }

            // Pitch: tune and transpose fold into the root while the zone tracks the keyboard 1:1, else into a group slot.
            z.pitchTracking = (float) std::clamp (v.keytrack / 100.0, 0.0, 2.0);
            if (v.keytrack < 0.0 || v.keytrack > 200.0)
                for (auto def : region.definitions)
                    if (classOf (def).entry.kind == K::pitchKeytrack)
                        approximated (def, "pitch_keytrack", "key tracking outside 0 … 200 % is clamped");

            const auto cents = v.tuneCents + 100.0 * v.transpose;
            auto semis = (int) std::round (cents / 100.0);
            z.fineTune = (float) (cents - 100.0 * semis);
            if (semis != 0 && juce::exactlyEqual (v.keytrack, 100.0) && root - semis >= 0 && root - semis <= 127)
            {
                root -= semis;
                semis = 0;
            }
            if (semis != 0)
            {
                SlotRequest s;
                s.source = ModSource::constant;
                s.target = ModTarget::pitch;
                s.amount = (float) std::clamp (semis, -96, 96);
                m.part.slots.push_back (s);
            }
            z.rootKey = clampKey (root);

            // Level and pan.
            auto level = v.volumeDb;
            if (! juce::exactlyEqual (v.ampKeytrack, 0.0))
            {
                z.keyScaleDbPerOct = (float) (12.0 * v.ampKeytrack);
                // Agate scales about the root, SFZ about amp_keycenter (default 60).
                level += v.ampKeytrack * (z.rootKey - (v.ampKeycenter ? *v.ampKeycenter + region.keyOffset : 60));
            }
            z.levelDb = (float) std::clamp (level, (double) silenceDb, 24.0);
            if (level > 24.0)
                for (auto def : region.definitions)
                    if (const auto k = classOf (def).entry.kind; k == K::volume || k == K::amplitude)
                        approximated (def, "volume", "a level above +24 dB is clamped");

            auto pan = v.pan;
            if (v.width && ! juce::exactlyEqual (*v.width, 100.0))
            {
                if (juce::exactlyEqual (*v.width, 0.0))
                    approximated (v.width.def, "width", "a stereo sample is not summed to mono; its balance follows pan");
                else
                    unsupported (v.width.def, "width", "a partial stereo width is not mapped; the sample plays at full width");
            }
            if (v.position && ! juce::exactlyEqual (*v.position, 0.0))
            {
                if (v.width && juce::exactlyEqual (*v.width, 0.0))
                {
                    pan += *v.position / 100.0;
                    approximated (v.position.def, "position", "the position of a mono-summed sample becomes pan");
                }
                else
                {
                    unsupported (v.position.def, "position", "a stereo image position is not mapped");
                }
            }
            z.pan = (float) std::clamp (pan, -1.0, 1.0);

            // Velocity curve: an instrument setting; differences are reported by the instrument pass.
            {
                // Regions of one instrument share a velocity curve almost always; build it once.
                auto key = std::make_pair (std::clamp (v.ampVeltrack, -100.0, 100.0) / 100.0, v.velPoints);
                if (! lastVelocity || lastVelocity->first != key)
                    lastVelocity.emplace (key, velocityCurveOf (key.first, key.second));
                m.velocity = lastVelocity->second;
            }
            m.velocityDef = v.velDef;

            // Positions.
            if (v.offset)
            {
                auto start = *v.offset;
                if (v.offsetMode && *v.offsetMode == "percent")
                {
                    if (frames)
                        start = *v.offset / 100.0 * (double) *frames;
                    else
                        approximated (v.offsetMode.def, "offset_mode=percent", "the sample was not read; the offset is taken in frames");
                }
                z.start = (std::int64_t) std::clamp (std::round (start), 0.0, (double) maxFrame - 1.0);
                z.anchor = z.start;
            }
            if (v.end && *v.end >= 0.0)
                z.end = (std::int64_t) std::clamp (std::round (*v.end) + 1.0, 1.0, (double) maxFrame);
            if (v.offsetMode && *v.offsetMode != "percent" && *v.offsetMode != "samples")
                report.definition (Severity::unsupported, "unknownValue", "offset_mode=" + *v.offsetMode, v.offsetMode.def, "an unknown offset mode; samples used");
            if (v.offsetRandom && *v.offsetRandom > 0.0)
            {
                const auto endFrame = z.end != endOfSample ? z.end : frames.value_or (-1);
                if (endFrame > z.start)
                {
                    const auto reach = std::min<double> ((double) (endFrame - z.start), 20.0 * rate);
                    SlotRequest s;
                    s.source = ModSource::random;
                    s.target = ModTarget::sampleStart;
                    s.amount = (float) std::clamp (*v.offsetRandom / reach, 0.0, 1.0);
                    m.part.slots.push_back (s);
                    approximated (v.offsetRandom.def, "offset_random", "a random start as a fraction of the zone's reach");
                }
                else
                {
                    unsupported (v.offsetRandom.def, "offset_random", "the sample's length is unknown; no random start");
                }
            }

            if (v.direction)
            {
                if (*v.direction == "reverse")
                    z.reverse = true;
                else if (*v.direction != "forward")
                    report.definition (Severity::unsupported, "unknownValue", "direction=" + *v.direction, v.direction.def, "an unknown direction; forward used");
            }

            if (v.count)
            {
                z.oneShot = true;
                if (*v.count > 1)
                    unsupported (v.count.def, "count", "repeats are not mapped; the sample plays once");
            }

            // Loops: an explicit mode, else the file's own loop (loop_mode page).
            auto& loop = z.loop;
            const auto fileLoop = hdr ? hdr->loop : std::nullopt;
            if (v.loopStart)
                loop.start = (std::int64_t) std::clamp (std::round (*v.loopStart), 0.0, (double) maxFrame - 1.0);
            else if (fileLoop)
                loop.start = fileLoop->first;
            if (v.loopEnd)
                loop.end = (std::int64_t) std::clamp (std::round (*v.loopEnd) + 1.0, 1.0, (double) maxFrame);
            else if (fileLoop)
                loop.end = fileLoop->second;

            const auto mode = v.loopMode ? *v.loopMode : juce::String();
            if (mode.isEmpty())
            {
                if (fileLoop)
                    loop.mode = LoopMode::forward;
            }
            else if (mode == "no_loop")
            {
            }
            else if (mode == "one_shot")
            {
                z.oneShot = true;
            }
            else if (mode == "loop_continuous")
            {
                loop.mode = LoopMode::forward;
            }
            else if (mode == "loop_sustain")
            {
                loop.mode = LoopMode::forward;
                loop.playToEndOnRelease = true;
            }
            else
            {
                report.definition (Severity::unsupported, "unknownValue", "loop_mode=" + mode, v.loopMode.def, "an unknown loop mode; no loop");
            }

            if (v.loopType)
            {
                const auto& t = *v.loopType;
                if (t == "backward")
                    loop.mode = loop.mode == LoopMode::off ? LoopMode::off : LoopMode::reverse;
                else if (t == "alternate")
                    loop.mode = loop.mode == LoopMode::off ? LoopMode::off : LoopMode::alternate;
                else if (t != "forward")
                    report.definition (Severity::unsupported, "unknownValue", "loop_type=" + t, v.loopType.def, "an unknown loop type; forward used");
            }

            if (v.loopCrossfade && *v.loopCrossfade > 0.0)
            {
                loop.crossfade = (std::int64_t) std::round (*v.loopCrossfade * rate);
                if (! hdr || hdr->info.rate <= 0.0)
                    approximated (v.loopCrossfade.def, "loop_crossfade", "the sample's rate is unknown; 48 kHz assumed");
            }

            // An unused loop outside the played range is dropped quietly rather than clamped with a report.
            if (loop.mode == LoopMode::off
                && (loop.start < z.start || (z.end != endOfSample && (loop.start >= z.end || (loop.end != endOfSample && loop.end > z.end)))))
                loop = LoopSettings { .start = z.start };

            // Selection rules.
            auto& rules = m.part.rules;
            if (v.trigger)
            {
                const auto& t = *v.trigger;
                if (t == "release")
                    rules.trigger = Trigger::release;
                else if (t == "release_key")
                {
                    rules.trigger = Trigger::release;
                    rules.releaseIgnoresSustain = true;
                }
                else if (t == "first")
                    rules.trigger = Trigger::first;
                else if (t == "legato")
                    rules.trigger = Trigger::legato;
                else if (t != "attack")
                    report.definition (Severity::unsupported, "unknownValue", "trigger=" + t, v.trigger.def, "an unknown trigger; attack used");
            }
            if (v.rtDecay || v.rtDecay1)
                rules.releaseDecay = (float) std::clamp (v.rtDecay ? *v.rtDecay : *v.rtDecay1, 0.0, 96.0);
            if (v.rtDead && *v.rtDead == "on")
                approximated (v.rtDead.def, "rt_dead", "release regions play whether or not the attack sample still sounds");

            if (v.seqLength && *v.seqLength > 1)
            {
                z.rrLength = std::min (*v.seqLength, maxRoundRobinLength);
                z.rrPosition = std::clamp (v.seqPosition ? *v.seqPosition : 1, 1, z.rrLength);
                if (*v.seqLength > maxRoundRobinLength)
                    approximated (v.seqLength.def, "seq_length", "round robins longer than 16 are cut to 16");
            }
            if (v.loRand || v.hiRand)
            {
                z.randomLo = (float) std::clamp (v.loRand ? *v.loRand : 0.0, 0.0, 1.0);
                z.randomHi = (float) std::clamp (v.hiRand ? *v.hiRand : 1.0, 0.0, 1.0);
            }

            if (v.swLo)
                m.swLo = clampKey (shift (*v.swLo));
            if (v.swHi)
                m.swHi = clampKey (shift (*v.swHi));
            if (v.swDefault)
                m.swDefault = clampKey (shift (*v.swDefault));

            {
                std::optional<KeySwitchRule> ks;
                int ksDef = -1;
                auto add = [&] (const Opt<int>& key, KeySwitchMode mode2)
                {
                    if (! key)
                        return;
                    if (ks)
                    {
                        approximated (key.def, "sw_down", "a group has one key-switch rule; the first is used");
                        return;
                    }
                    ks = KeySwitchRule { clampKey (shift (*key)), clampKey (shift (*key)), mode2 };
                    ksDef = key.def;
                };
                add (v.swLast, KeySwitchMode::last);
                if (! ks && (v.swLolast || v.swHilast))
                {
                    const auto l = clampKey (shift (v.swLolast ? *v.swLolast : *v.swHilast));
                    const auto h = clampKey (shift (v.swHilast ? *v.swHilast : *v.swLolast));
                    ks = KeySwitchRule { std::min (l, h), std::max (l, h), KeySwitchMode::last };
                }
                add (v.swDown, KeySwitchMode::down);
                add (v.swUp, KeySwitchMode::up);
                add (v.swPrevious, KeySwitchMode::previous);
                juce::ignoreUnused (ksDef);
                rules.keySwitch = ks;
                if (v.swLabel)
                    m.part.swLabel = *v.swLabel;
            }

            if (v.loChan || v.hiChan)
            {
                const auto l = std::clamp (v.loChan ? *v.loChan : 1, 1, 16), h = std::clamp (v.hiChan ? *v.hiChan : 16, 1, 16);
                if (l != 1 || h != 16)
                    rules.channel = IntRange { std::min (l, h), std::max (l, h) };
            }
            for (const auto& [cc, range] : v.ccRanges)
            {
                const auto l = std::clamp (range.first ? *range.first : 0, 0, 127), h = std::clamp (range.second ? *range.second : 127, 0, 127);
                if (l == 0 && h == 127)
                    continue;
                if (cc > 127 || (int) rules.cc.size() >= maxCcRules)
                {
                    const auto d = range.first ? range.first.def : range.second.def;
                    approximated (d, "loccN", cc > 127 ? juce::String ("CC numbers above 127 are not read") : "a group holds at most 4 CC ranges; the rest are ignored");
                    continue;
                }
                rules.cc.push_back ({ cc, std::min (l, h), std::max (l, h) });
            }
            if (v.loBend || v.hiBend)
            {
                const auto l = (float) std::clamp ((v.loBend ? *v.loBend : -8192.0) / 8192.0, -1.0, 1.0);
                const auto h = (float) std::clamp ((v.hiBend ? *v.hiBend : 8192.0) / 8192.0, -1.0, 1.0);
                if (l > -1.0f || h < 1.0f)
                    rules.bend = FloatRange { std::min (l, h), std::max (l, h) };
            }
            if (v.loBpm || v.hiBpm)
            {
                const auto l = (float) std::clamp (v.loBpm ? *v.loBpm : 0.0, 0.0, 999.0);
                const auto h = (float) std::clamp (v.hiBpm ? *v.hiBpm : 500.0, 0.0, 999.0);
                if (l > 0.0f || h < 500.0f)
                    rules.tempo = FloatRange { std::min (l, h), std::max (l, h) };
            }

            // Choke: SFZ numbers, turned into classes once every region is read.
            m.part.chokeNumber = v.group ? *v.group : 0;
            m.part.offBy = v.offBy ? *v.offBy : 0;
            if (v.offMode)
            {
                if (*v.offMode == "normal")
                    m.part.chokeRelease = true;
                else if (*v.offMode == "time")
                    m.part.chokeFade = (float) std::clamp (v.offTime ? *v.offTime : 0.006, 0.002, 0.5);
                else if (*v.offMode != "fast")
                    report.definition (Severity::unsupported, "unknownValue", "off_mode=" + *v.offMode, v.offMode.def, "an unknown off mode; fast used");
            }
            if (v.offTime && ! (v.offMode && *v.offMode == "time"))
                report.definition (Severity::info, "ignored", "off_time", v.offTime.def, "off_time applies with off_mode=time only");

            if (v.polyphony)
                m.part.voiceLimit = std::clamp (*v.polyphony, 0, maxPolyphony);
            if (v.notePolyphony)
            {
                m.part.notePolyphony = std::clamp (*v.notePolyphony, 0, 16);
                if (*v.notePolyphony > 16)
                    approximated (v.notePolyphony.def, "note_polyphony", "a note polyphony above 16 is clamped");
            }
            if (v.selfMask)
                m.part.selfMask = *v.selfMask != "off";

            if (v.output)
            {
                if (*v.output >= 0 && *v.output < numOutputBuses)
                    z.output = *v.output;
                else
                {
                    z.output = 0;
                    approximated (v.output.def, "output", "outputs above 8 play through Main");
                }
            }

            // Envelopes: SFZ's defaults (ampeg_release 0.001 s, sustain 100 %; fileg and pitcheg sustain 0).
            for (int e = 0; e < 3; ++e)
            {
                auto& env = m.env[(size_t) e];
                env.stage = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, e == 0 ? 1.0f : 0.0f, e == 0 ? 0.001f : 0.0f };
                for (int s = 0; s < numStages; ++s)
                    if (const auto& o = v.eg[(size_t) e][(size_t) s])
                        env.stage[(size_t) s] = s == stSustain ? (float) std::clamp (*o / 100.0, 0.0, 1.0) : (float) std::clamp (*o, 0.0, 20.0);

                if (! juce::exactlyEqual (env.stage[stStart], 0.0f))
                    unsupported (v.eg[(size_t) e][stStart].def, juce::String (e == 0 ? "ampeg" : e == 1 ? "fileg" : "pitcheg") + "_start",
                                 "an envelope start level is not mapped; it starts at 0");

                for (int s = 0; s < 3; ++s)
                    if (const auto& o = v.egShape[(size_t) e][(size_t) s])
                    {
                        // ARIA: positive shapes start slowly; the engine's positive curves move early.
                        env.curve[(size_t) s] = (float) std::clamp (-*o / 10.0, -1.0, 1.0);
                        env.curveDef[(size_t) s] = o.def;
                        approximated (o.def, juce::String (e == 0 ? "ampeg" : e == 1 ? "fileg" : "pitcheg") + "_" + stageNames[s == 0 ? stAttack : s == 1 ? stDecay : stRelease] + "_shape",
                                      "the curve law differs from ARIA's");
                    }

                for (int s = 0; s < numStages; ++s)
                {
                    const auto& vel = v.egVel2[(size_t) e][(size_t) s];
                    if (! vel || juce::exactlyEqual (*vel, 0.0))
                        continue;
                    if (e != 0 || s == stStart)
                    {
                        unsupported (vel.def, classOf (vel.def).what, "not mapped in Agate v1; ignored");
                        continue;
                    }

                    SlotRequest slot;
                    slot.source = ModSource::velocity;
                    if (s == stSustain)
                    {
                        slot.target = envSustainTarget (0);
                        slot.amount = (float) (*vel / 100.0);
                    }
                    else
                    {
                        const auto base = (double) env.stage[(size_t) s];
                        if (base <= 0.0 && *vel <= 0.0)
                            continue;
                        static constexpr int stageIndex[] { 0, -1, 1, 2, 3, -1, 4 };
                        slot.target = envTimeTarget (0, stageIndex[s]);
                        slot.amount = (float) std::clamp (std::log2 (std::max (base + *vel, 1.0e-4) / std::max (base, 1.0e-4)), -5.0, 5.0);
                        approximated (vel.def, classOf (vel.def).what, "a velocity-to-time amount in seconds becomes octaves at the base time");
                    }
                    m.part.slots.push_back (slot);
                }
            }

            for (int e = 1; e < 3; ++e)
            {
                const auto depth = v.egDepth[(size_t) e] ? *v.egDepth[(size_t) e] : 0.0;
                const auto velDepth = v.egVel2Depth[(size_t) e] ? *v.egVel2Depth[(size_t) e] : 0.0;
                if (juce::exactlyEqual (depth, 0.0) && juce::exactlyEqual (velDepth, 0.0))
                    continue;
                SlotRequest slot;
                slot.source = e == 1 ? ModSource::env2 : ModSource::env3;
                slot.target = e == 1 ? ModTarget::filter1Cutoff : ModTarget::pitch;
                if (! juce::exactlyEqual (velDepth, 0.0))
                {
                    slot.via = ModSource::velocity;
                    slot.amountAtViaMin = (float) (depth / 100.0);
                }
                slot.amount = (float) ((depth + velDepth) / 100.0);
                m.part.slots.push_back (slot);
            }

            // LFOs (v1): filter, pitch, amplitude; triangles, slots to their targets.
            static constexpr ModTarget lfoTargets[] { ModTarget::filter1Cutoff, ModTarget::pitch, ModTarget::volume };
            for (int l = 0; l < 3; ++l)
            {
                auto& lfo = m.lfo[(size_t) l];
                if (v.lfoFreq[(size_t) l])
                {
                    lfo.freq = (float) *v.lfoFreq[(size_t) l];
                    lfo.def = v.lfoFreq[(size_t) l].def;
                }
                if (v.lfoDelay[(size_t) l])
                    lfo.delay = (float) *v.lfoDelay[(size_t) l];
                if (v.lfoFade[(size_t) l])
                    lfo.fade = (float) *v.lfoFade[(size_t) l];

                const auto scale = l == 2 ? 1.0 : 0.01;     // dB for amplitude, cents elsewhere
                const auto depth = v.lfoDepth[(size_t) l] ? *v.lfoDepth[(size_t) l] * scale : 0.0;
                bool first = true;
                for (const auto& [cc, extra] : v.lfoDepthCc[(size_t) l])
                {
                    if (! extra)
                        continue;
                    SlotRequest slot;
                    slot.source = (ModSource) ((int) ModSource::lfo1 + l);
                    slot.target = lfoTargets[l];
                    slot.via = ModSource::cc;
                    slot.viaNumber = std::clamp (cc, 0, 127);
                    slot.amountAtViaMin = first ? (float) depth : 0.0f;
                    slot.amount = slot.amountAtViaMin + (float) (*extra * scale);
                    m.part.slots.push_back (slot);
                    first = false;
                }
                if (first && ! juce::exactlyEqual (depth, 0.0))
                {
                    SlotRequest slot;
                    slot.source = (ModSource) ((int) ModSource::lfo1 + l);
                    slot.target = lfoTargets[l];
                    slot.amount = (float) depth;
                    m.part.slots.push_back (slot);
                }
                for (const auto& [cc, extra] : v.lfoFreqCc[(size_t) l])
                {
                    if (! extra || juce::exactlyEqual (*extra, 0.0))
                        continue;
                    const auto base = std::max (0.01, (double) lfo.freq);
                    SlotRequest slot;
                    slot.source = ModSource::cc;
                    slot.number = std::clamp (cc, 0, 127);
                    slot.target = lfoRateTarget (l);
                    slot.amount = (float) std::clamp (std::log2 (std::max (0.01, base + *extra) / base), -5.0, 5.0);
                    m.part.slots.push_back (slot);
                    approximated (extra.def, classOf (extra.def).what, "a rate change in Hz becomes octaves at the base rate");
                }
            }

            // Filters.
            for (int fi = 0; fi < 2; ++fi)
            {
                auto& flt = m.filter[(size_t) fi];
                flt.on = (bool) v.cutoff[(size_t) fi];
                if (flt.on)
                    flt.cutoffHz = (float) std::clamp (*v.cutoff[(size_t) fi], 20.0, 20000.0);
                if (v.resonance[(size_t) fi])
                    flt.resonance = (float) std::clamp (*v.resonance[(size_t) fi] / sfzResonanceDbAtFull, 0.0, 1.0);
                if (v.filKeytrack[(size_t) fi])
                {
                    flt.keyTrack = (float) std::clamp (*v.filKeytrack[(size_t) fi] / 100.0, 0.0, 2.0);
                    flt.keyTrackDef = v.filKeytrack[(size_t) fi].def;
                }
                if (v.filKeycenter[(size_t) fi])
                {
                    flt.keyCenter = clampKey (*v.filKeycenter[(size_t) fi]);
                    flt.keyCenterDef = v.filKeycenter[(size_t) fi].def;
                }
                if (const auto& t = v.filType[(size_t) fi])
                {
                    flt.typeDef = t.def;
                    const auto& s = *t;
                    const auto what = juce::String (fi == 0 ? "fil_type=" : "fil2_type=") + s;
                    if (s == "lpf_2p" || s == "lpf_2p_sv")
                        flt.mode = FilterMode::lowpass;
                    else if (s == "lpf_4p")
                    {
                        flt.mode = FilterMode::lowpass;
                        flt.slope24 = true;
                    }
                    else if (s == "hpf_2p" || s == "hpf_2p_sv")
                        flt.mode = FilterMode::highpass;
                    else if (s == "hpf_4p")
                    {
                        flt.mode = FilterMode::highpass;
                        flt.slope24 = true;
                    }
                    else if (s == "lpf_1p" || s == "hpf_1p")
                    {
                        flt.mode = s == "lpf_1p" ? FilterMode::lowpass : FilterMode::highpass;
                        approximated (t.def, what, "a one-pole filter becomes the 12 dB one");
                    }
                    else if (s == "lpf_6p" || s == "hpf_6p")
                    {
                        flt.mode = s == "lpf_6p" ? FilterMode::lowpass : FilterMode::highpass;
                        flt.slope24 = true;
                        approximated (t.def, what, "a six-pole filter becomes the 24 dB one");
                    }
                    else if (s.startsWith ("bpf_"))
                        flt.mode = FilterMode::bandpass;
                    else if (s.startsWith ("brf_"))
                        flt.mode = FilterMode::notch;
                    else if (s == "pkf_2p")
                        flt.mode = FilterMode::peak;
                    else
                    {
                        unsupported (t.def, what, "a filter type Agate does not have; the filter is off");
                        flt.on = false;
                    }
                }
                if (const auto& vt = v.filVeltrack[(size_t) fi]; vt && ! juce::exactlyEqual (*vt, 0.0))
                {
                    SlotRequest slot;
                    slot.source = ModSource::velocity;
                    slot.target = fi == 0 ? ModTarget::filter1Cutoff : ModTarget::filter2Cutoff;
                    slot.amount = (float) std::clamp (*vt / 100.0, -120.0, 120.0);
                    m.part.slots.push_back (slot);
                }
            }

            if (v.bendUp || v.bendDown)
            {
                m.bendUp = (int) std::clamp (std::round (std::abs (v.bendUp ? *v.bendUp : 200.0) / 100.0), 0.0, 96.0);
                m.bendDown = (int) std::clamp (std::round (std::abs (v.bendDown ? *v.bendDown : -200.0) / 100.0), 0.0, 96.0);
                m.bendDef = v.bendUp ? v.bendUp.def : v.bendDown.def;
                for (const auto* o : { &v.bendUp, &v.bendDown })
                    if (*o && ! juce::exactlyEqual (std::fmod (std::abs (**o), 100.0), 0.0))
                        approximated (o->def, "bend_up", "bend ranges are whole semitones");
            }

            // CC modulation.
            for (const auto& [key, mod] : v.ccMods)
                ccSlot (mod, z, frames, rate, m);

            if (z.keyLo > z.keyHi || z.velLo > z.velHi)
            {
                report.region (Severity::unsupported, "dropped", "xfin_lokey", regionIndex, "a crossfade leaves the region no key or velocity; left out");
                m.keep = false;
            }
        }

        void ccSlot (const CcMod& mod, const Zone& z, std::optional<std::int64_t> frames, double rate, Mapped& m)
        {
            if (! mod.hasAmount)
            {
                if (mod.curveDef >= 0)
                    report.definition (Severity::info, "ignored", classOf (mod.curveDef).what, mod.curveDef, "a curve for a modulation that is not set");
                return;
            }

            const auto def = mod.amountDef;
            const auto what = juce::String (classOf (def).what);
            if (mod.cc > 127)
            {
                unsupported (def, what, "CC numbers above 127 (ARIA's extended CCs) are not mapped");
                return;
            }

            SlotRequest s;
            s.source = ModSource::cc;
            s.number = mod.cc;
            const auto a = mod.amount;

            switch (mod.target)
            {
                case ccAmplitude:
                    // amplitude_onccN=100 scales the gain by the CC: Level = 1 − (1 − cc).
                    s.target = ModTarget::level;
                    s.invert = true;
                    s.amount = -a / 100.0f;
                    if (! juce::exactlyEqual (a, 100.0f))
                        approximated (def, what, "an amplitude amount other than 100 % scales from full level, not from silence");
                    break;
                case ccVolume:      s.target = ModTarget::volume; s.amount = a; break;
                case ccPan:         s.target = ModTarget::pan; s.amount = a / 100.0f; break;
                case ccPitch:       s.target = ModTarget::pitch; s.amount = a / 100.0f; break;
                case ccCutoff:      s.target = mod.filter == 0 ? ModTarget::filter1Cutoff : ModTarget::filter2Cutoff; s.amount = a / 100.0f; break;
                case ccResonance:
                    s.target = mod.filter == 0 ? ModTarget::filter1Resonance : ModTarget::filter2Resonance;
                    s.amount = a / sfzResonanceDbAtFull;
                    break;
                case ccOffset:
                {
                    const auto endFrame = z.end != endOfSample ? z.end : frames.value_or (-1);
                    if (endFrame <= z.start)
                    {
                        unsupported (def, what, "the sample's length is unknown; the start offset by CC is not mapped");
                        return;
                    }
                    s.target = ModTarget::sampleStart;
                    s.amount = (float) std::clamp ((double) a / std::min<double> ((double) (endFrame - z.start), 20.0 * rate), -1.0, 1.0);
                    approximated (def, what, "a start offset in frames becomes a fraction of the zone's reach");
                    break;
                }
                case ccEnvStage:
                {
                    if (mod.stage == stSustain)
                    {
                        s.target = envSustainTarget (0);
                        s.amount = a / 100.0f;
                        break;
                    }
                    static constexpr int stageIndex[] { 0, -1, 1, 2, 3, -1, 4 };
                    const auto base = (double) m.env[0].stage[(size_t) mod.stage];
                    if (stageIndex[mod.stage] < 0 || base <= 0.0)
                    {
                        unsupported (def, what, "a time added by CC to a stage of length 0 has no octave equivalent");
                        return;
                    }
                    s.target = envTimeTarget (0, stageIndex[mod.stage]);
                    s.amount = (float) std::clamp (std::log2 (std::max (base + a, 1.0e-4) / base), -5.0, 5.0);
                    approximated (def, what, "a time in seconds becomes octaves at the base time");
                    break;
                }
                default:
                    return;
            }

            if (mod.curveDef >= 0)
            {
                const auto it = parsed.curves.find (mod.curve);
                if (it == parsed.curves.end())
                    report.definition (Severity::error, "unknownValue", classOf (mod.curveDef).what, mod.curveDef, "no <curve> with this index; linear used");
                else
                {
                    auto cached = curveCache.find (mod.curve);
                    if (cached == curveCache.end())
                        cached = curveCache.emplace (mod.curve, curvePoints (it->second)).first;
                    s.points = cached->second;
                }
            }

            const auto limit = infoOf (s.target).amountLimit;
            if (std::abs (s.amount) > limit)
                approximated (def, what, "the amount exceeds the target's limit and is clamped");
            s.amount = std::clamp (s.amount, -limit, limit);
            m.part.slots.push_back (s);
        }
    };

    //==============================================================================
    /** The most common of a value across regions; ties go to the first seen. */
    template <typename T>
    struct Mode
    {
        std::vector<std::pair<std::string, T>> order;
        std::unordered_map<std::string, std::pair<size_t, int>> counts;     // key → (order index, count)

        void add (const std::string& key, const T& value)
        {
            auto [it, inserted] = counts.try_emplace (key, order.size(), 0);
            if (inserted)
                order.emplace_back (key, value);
            ++it->second.second;
        }

        std::optional<std::pair<std::string, T>> best() const
        {
            const std::pair<std::string, T>* best = nullptr;
            int bestCount = 0;
            for (const auto& entry : order)
            {
                const auto c = counts.at (entry.first).second;
                if (c > bestCount)
                {
                    bestCount = c;
                    best = &entry;
                }
            }
            if (best == nullptr)
                return std::nullopt;
            return *best;
        }
    };

    std::string floatKey (float x) { return json::formatFloat (x); }

    juce::String relativePath (const juce::File& file, const juce::File& folder)
    {
        return file.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
    }

    Severity validationSeverity (const juce::String& code)
    {
        if (code == "idRedrawn")
            return Severity::info;
        if (code == "danglingReference")
            return Severity::error;
        return Severity::approximated;
    }
} // namespace

//==============================================================================
std::optional<SfzSampleHeader> readSfzSampleHeader (const juce::File& file)
{
    if (! file.existsAsFile())
        return std::nullopt;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return std::nullopt;

    stream::boundLength (*reader);
    SfzSampleHeader h;
    h.info.frames = reader->lengthInSamples;
    h.info.rate = reader->sampleRate;
    h.info.channels = (int) reader->numChannels;
    h.info.bits = (int) reader->bitsPerSample;
    h.info.format = file.getFileExtension().trimCharactersAtStart (".").toLowerCase();

    const auto& meta = reader->metadataValues;
    if (meta.containsKey ("MidiUnityNote"))
        h.unityNote = std::clamp (meta["MidiUnityNote"].getIntValue(), 0, 127);
    if (meta["NumSampleLoops"].getIntValue() > 0 && meta.containsKey ("Loop0Start") && meta.containsKey ("Loop0End"))
    {
        // The smpl loop end is read as inclusive (NOTES.md, WAV, AIFF metadata: not verified).
        const auto start = meta["Loop0Start"].getLargeIntValue();
        const auto end = meta["Loop0End"].getLargeIntValue() + 1;
        if (start >= 0 && end > start)
            h.loop = std::make_pair ((std::int64_t) start, (std::int64_t) end);
    }
    return h;
}

DocumentRead importSfz (const juce::File& sfzFile, const SfzImportOptions& options)
{
    const auto bytes = sfz::readFileBytes (sfzFile, options.limits.maxTotalBytes);
    if (! bytes.has_value())
    {
        DocumentRead read;
        read.result = juce::Result::fail ("Cannot read " + sfzFile.getFullPathName());
        read.report.format = "sfz";
        read.report.file = sfzFile.getFullPathName();
        return read;
    }

    auto read = importSfzText (*bytes, sfzFile, options);
    if (read.result.wasOk() && read.instrument.meta.importedFrom.has_value())
        if (const auto fp = fingerprintOf (sfzFile))
            read.instrument.meta.importedFrom->fingerprint = *fp;
    return read;
}

DocumentRead importSfzText (std::string_view text, const juce::File& sfzFile, const SfzImportOptions& options)
{
    DocumentRead read;
    read.report.format = "sfz";
    read.report.file = sfzFile.getFullPathName();

    const auto limits = options.limits;
    sfz::FileReader includeReader = options.includeReader;
    if (! includeReader)
        includeReader = [limits] (const juce::File& f) { return sfz::readFileBytes (f, limits.maxTotalBytes); };

    const auto parsed = sfz::parse (text, sfzFile, includeReader, limits);
    Collector report (parsed);

    for (const auto& item : parsed.items)
        report.text ((Severity) item.severity, juce::String (item.code), juce::String (item.what), item.file, item.line, juce::String (item.message));

    const auto folder = sfzFile.getParentDirectory();
    auto fileOf = [&folder] (const juce::String& path)
    {
        return juce::File::isAbsolutePath (path) || path.matchesWildcard ("?:/*", true) ? juce::File (path) : folder.getChildFile (path);
    };

    std::unordered_map<std::string, std::optional<SfzSampleHeader>> headers;
    const std::function<std::optional<SfzSampleHeader> (const juce::String&)> headerOf = [&] (const juce::String& path) -> std::optional<SfzSampleHeader>
    {
        const auto key = path.toStdString();
        if (const auto it = headers.find (key); it != headers.end())
            return it->second;
        const auto file = fileOf (path);
        auto h = options.sampleReader ? options.sampleReader (file) : readSfzSampleHeader (file);
        headers.emplace (key, h);
        return h;
    };

    // Opcodes outside any header and in <control>.
    std::map<int, std::pair<float, int>> setCc;
    std::map<int, std::pair<juce::String, int>> labelCc;
    for (auto def : parsed.outsideDefinitions)
    {
        const auto c = classify (parsed.definitions[(size_t) def].name);
        report.definition (Severity::info, "ignored", juce::String (c.what), def, "an opcode before any header is ignored");
    }

    auto controlOpcode = [&] (int def, bool inControl)
    {
        const auto& d = parsed.definitions[(size_t) def];
        const auto c = classify (d.name);
        const auto cc = c.digits.empty() ? -1 : (int) std::min<long long> (c.digits[0], 100000);
        if ((c.entry.kind == K::setCc || c.entry.kind == K::setHdcc) && cc >= 0)
        {
            if (const auto n = sfz::parseNumber (d.value))
            {
                const auto v = c.entry.kind == K::setHdcc ? *n * 127.0 : *n;
                if (cc <= 127)
                    setCc[cc] = { (float) std::clamp (v, 0.0, 127.0), def };
                else
                    report.definition (Severity::unsupported, "unsupported", juce::String (c.what), def, "CC numbers above 127 are not mapped");
            }
            return true;
        }
        if (c.entry.kind == K::labelCc && cc >= 0)
        {
            if (cc <= 127)
                labelCc[cc] = { sfz::toString (d.value).trim(), def };
            return true;
        }
        if (inControl)
        {
            if (c.entry.kind == K::ignored || c.entry.kind == K::unknown || c.entry.kind == K::unsupported)
                report.definition (c.entry.kind == K::ignored ? Severity::info : Severity::unsupported,
                                   c.entry.kind == K::ignored ? "ignored" : c.entry.kind == K::unknown ? "unknownKey" : "unsupported",
                                   juce::String (c.what), def, "not a <control> opcode Agate reads; ignored");
            else
                report.definition (Severity::info, "ignored", juce::String (c.what), def, "an opcode under <control> applies to no region; ignored");
        }
        return false;
    };

    RegionMapper mapper (parsed, report, folder, headerOf);

    for (auto def : parsed.controlDefinitions)
        controlOpcode (def, true);

    std::vector<bool> controlSeen (parsed.definitions.size(), false);
    for (const auto& region : parsed.regions)
        for (auto def : region.definitions)
        {
            if (controlSeen[(size_t) def])
                continue;
            controlSeen[(size_t) def] = true;
            const auto kind = mapper.classOf (def).entry.kind;
            if (kind == K::setCc || kind == K::setHdcc || kind == K::labelCc)
                controlOpcode (def, false);
        }

    // Regions.
    std::vector<Mapped> mapped;
    mapped.reserve (parsed.regions.size());
    for (size_t r = 0; r < parsed.regions.size(); ++r)
    {
        auto m = mapper.map ((int) r);
        if (m.keep)
            mapped.push_back (std::move (m));
    }

    auto& inst = read.instrument;
    inst.meta.name = sfzFile.getFileNameWithoutExtension().isNotEmpty() ? sfzFile.getFileNameWithoutExtension() : juce::String ("SFZ");
    inst.meta.importedFrom = ImportedFrom { "sfz", sfzFile.getFullPathName(), juce::Time::getCurrentTime().toISO8601 (true), {} };

    // Instrument level: the most common value; zones carry the differences as offsets where the engine has them.
    {
        // ENV 1 (amp), 2 (filter), 3 (pitch): times and sustain become zone offsets.
        for (int e = 0; e < 3; ++e)
        {
            const bool used = e == 0 || std::any_of (mapped.begin(), mapped.end(), [e] (const Mapped& m) { return m.env[(size_t) e].used; });
            if (! used)
                continue;

            std::array<float, numStages> base {};
            for (int s = 0; s < numStages; ++s)
            {
                if (s == stStart)
                    continue;
                Mode<float> mode;
                for (const auto& m : mapped)
                    mode.add (floatKey (m.env[(size_t) e].stage[(size_t) s]), m.env[(size_t) e].stage[(size_t) s]);
                base[(size_t) s] = mode.best() ? mode.best()->second : 0.0f;
            }

            for (int c = 0; c < 3; ++c)
            {
                Mode<float> mode;
                for (const auto& m : mapped)
                    mode.add (floatKey (m.env[(size_t) e].curve[(size_t) c]), m.env[(size_t) e].curve[(size_t) c]);
                if (const auto b = mode.best())
                {
                    auto& env = inst.voice.env[(size_t) e];
                    (c == 0 ? env.attackCurve : c == 1 ? env.decayCurve : env.releaseCurve) = b->second;
                    for (const auto& m : mapped)
                        if (! juce::exactlyEqual (m.env[(size_t) e].curve[(size_t) c], b->second) && m.env[(size_t) e].curveDef[(size_t) c] >= 0)
                            report.definition (Severity::approximated, "perInstrument", "envelope curve", m.env[(size_t) e].curveDef[(size_t) c],
                                               "envelope curves are per instrument; the most common is used");
                }
            }

            auto& env = inst.voice.env[(size_t) e];
            env.delay = base[stDelay];
            env.hold = base[stHold];
            if (e == 0)
            {
                inst.globals.ampAttack = base[stAttack] * 1000.0f;
                inst.globals.ampDecay = base[stDecay] * 1000.0f;
                inst.globals.ampSustain = base[stSustain] * 100.0f;
                inst.globals.ampRelease = base[stRelease] * 1000.0f;
            }
            else
            {
                env.attack = base[stAttack];
                env.decay = base[stDecay];
                env.sustain = base[stSustain];
                env.release = base[stRelease];
            }

            static constexpr int timeStages[] { stDelay, stAttack, stHold, stDecay, stRelease };
            for (auto& m : mapped)
            {
                for (int t = 0; t < 5; ++t)
                    m.zone.offsets.envTime[(size_t) e][(size_t) t] = m.env[(size_t) e].stage[(size_t) timeStages[t]] - base[(size_t) timeStages[t]];
                m.zone.offsets.envSustain[(size_t) e] = m.env[(size_t) e].stage[stSustain] - base[stSustain];
            }
        }

        // Filters: mode, key tracking per instrument; cutoff and resonance per zone as offsets.
        for (int f = 0; f < 2; ++f)
        {
            Mode<int> modeOf;
            for (const auto& m : mapped)
            {
                const auto& flt = m.filter[(size_t) f];
                const auto k = flt.on ? (int) flt.mode * 2 + (flt.slope24 ? 1 : 0) : -1;
                modeOf.add (std::to_string (k), k);
            }
            const auto chosen = modeOf.best() ? modeOf.best()->second : -1;
            auto& fs = inst.voice.filters[(size_t) f];
            if (chosen < 0)
            {
                fs.mode = FilterMode::off;
                for (const auto& m : mapped)
                    if (m.filter[(size_t) f].on && m.filter[(size_t) f].typeDef >= 0)
                        report.definition (Severity::approximated, "perInstrument", f == 0 ? "fil_type" : "fil2_type", m.filter[(size_t) f].typeDef,
                                           "most regions have no filter; the instrument's filter is off");
                continue;
            }

            fs.mode = (FilterMode) (chosen / 2);
            fs.slope24 = chosen % 2 == 1;

            Mode<float> cutoff, resonance, keyTrack;
            Mode<int> keyCenter;
            for (const auto& m : mapped)
            {
                const auto& flt = m.filter[(size_t) f];
                if (! flt.on)
                    continue;
                cutoff.add (floatKey (flt.cutoffHz), flt.cutoffHz);
                resonance.add (floatKey (flt.resonance), flt.resonance);
                keyTrack.add (floatKey (flt.keyTrack), flt.keyTrack);
                keyCenter.add (std::to_string (flt.keyCenter), flt.keyCenter);
            }
            const auto baseCutoff = cutoff.best()->second;
            const auto baseRes = resonance.best()->second;
            fs.keyTrack = keyTrack.best()->second;
            fs.keyCenter = keyCenter.best()->second;
            inst.globals.filterCutoff[(size_t) f] = baseCutoff;
            inst.globals.filterResonance[(size_t) f] = baseRes * 100.0f;

            for (auto& m : mapped)
            {
                const auto& flt = m.filter[(size_t) f];
                const auto k = flt.on ? (int) flt.mode * 2 + (flt.slope24 ? 1 : 0) : -1;
                if (! flt.on)
                {
                    // An unfiltered region under a filtered instrument: opened as far as the offsets reach.
                    m.zone.offsets.cutoff[(size_t) f] = fs.mode == FilterMode::highpass ? -120.0f : 120.0f;
                    report.region (Severity::approximated, "perInstrument", f == 0 ? "cutoff" : "cutoff2", m.region,
                                   "regions without a filter under a filtered instrument: the cutoff is opened by +120 st");
                    continue;
                }
                m.zone.offsets.cutoff[(size_t) f] = (float) (12.0 * std::log2 ((double) flt.cutoffHz / (double) baseCutoff));
                m.zone.offsets.resonance[(size_t) f] = flt.resonance - baseRes;
                if (k != chosen && flt.typeDef >= 0)
                    report.definition (Severity::approximated, "perInstrument", f == 0 ? "fil_type" : "fil2_type", flt.typeDef,
                                       "filter types are per instrument; the most common is used");
                if (! juce::exactlyEqual (flt.keyTrack, fs.keyTrack) && flt.keyTrackDef >= 0)
                    report.definition (Severity::approximated, "perInstrument", f == 0 ? "fil_keytrack" : "fil2_keytrack", flt.keyTrackDef,
                                       "filter key tracking is per instrument; the most common is used");
                if (flt.keyCenter != fs.keyCenter && flt.keyCenterDef >= 0)
                    report.definition (Severity::approximated, "perInstrument", f == 0 ? "fil_keycenter" : "fil2_keycenter", flt.keyCenterDef,
                                       "filter key centres are per instrument; the most common is used");
            }
        }

        // LFOs.
        for (int l = 0; l < 3; ++l)
        {
            Mode<Lfo> mode;
            bool any = false;
            for (const auto& m : mapped)
            {
                const auto& lfo = m.lfo[(size_t) l];
                if (lfo.def < 0 && juce::exactlyEqual (lfo.delay, 0.0f) && juce::exactlyEqual (lfo.fade, 0.0f))
                    continue;
                any = true;
                mode.add (floatKey (lfo.freq) + "," + floatKey (lfo.delay) + "," + floatKey (lfo.fade), lfo);
            }
            if (! any)
                continue;
            const auto chosen = mode.best()->second;
            auto& ls = inst.voice.lfo[(size_t) l];
            ls.shape = LfoShape::triangle;
            ls.rateHz = std::clamp (chosen.freq, 0.01f, 100.0f);
            ls.delay = std::clamp (chosen.delay, 0.0f, 10.0f);
            ls.fade = std::clamp (chosen.fade, 0.0f, 10.0f);
            for (const auto& m : mapped)
            {
                const auto& lfo = m.lfo[(size_t) l];
                if (lfo.def >= 0 && (! juce::exactlyEqual (lfo.freq, chosen.freq) || ! juce::exactlyEqual (lfo.delay, chosen.delay) || ! juce::exactlyEqual (lfo.fade, chosen.fade)))
                    report.definition (Severity::approximated, "perInstrument", l == 0 ? "fillfo_freq" : l == 1 ? "pitchlfo_freq" : "amplfo_freq", lfo.def,
                                       "LFOs are per instrument; the most common settings are used");
            }
        }

        // Velocity curve and bend ranges.
        {
            Mode<VelocityCurve> mode;
            for (const auto& m : mapped)
            {
                std::string k = std::to_string ((int) m.velocity.preset);
                for (const auto& [x, y] : m.velocity.points)
                    k += ";" + floatKey (x) + ":" + floatKey (y);
                mode.add (k, m.velocity);
            }
            if (const auto b = mode.best())
            {
                inst.voice.velocityCurve = b->second;
                for (const auto& m : mapped)
                    if (! (m.velocity == b->second) && m.velocityDef >= 0)
                        report.definition (Severity::approximated, "perInstrument", "amp_veltrack", m.velocityDef,
                                           "the velocity curve is per instrument; the most common is used");
            }

            Mode<std::pair<int, int>> bends;
            for (const auto& m : mapped)
                bends.add (std::to_string (m.bendUp) + "," + std::to_string (m.bendDown), { m.bendUp, m.bendDown });
            if (const auto b = bends.best())
            {
                inst.voice.bendUp = b->second.first;
                inst.voice.bendDown = b->second.second;
                for (const auto& m : mapped)
                    if ((m.bendUp != b->second.first || m.bendDown != b->second.second) && m.bendDef >= 0)
                        report.definition (Severity::approximated, "perInstrument", "bend_up", m.bendDef, "bend ranges are per instrument; the most common is used");
            }
        }

        // Key switches: the range the regions name, else the span of their switches.
        {
            std::optional<int> lo, hi, def;
            Mode<int> los, his, defs;
            int switchLo = 128, switchHi = -1;
            for (const auto& m : mapped)
            {
                if (m.swLo)
                    los.add (std::to_string (*m.swLo), *m.swLo);
                if (m.swHi)
                    his.add (std::to_string (*m.swHi), *m.swHi);
                if (m.swDefault)
                    defs.add (std::to_string (*m.swDefault), *m.swDefault);
                if (const auto& ks = m.part.rules.keySwitch; ks && ks->mode == KeySwitchMode::last)
                {
                    switchLo = std::min (switchLo, ks->lo);
                    switchHi = std::max (switchHi, ks->hi);
                }
            }
            if (los.best() && his.best())
            {
                lo = los.best()->second;
                hi = his.best()->second;
            }
            else if (switchHi >= 0)
            {
                lo = switchLo;
                hi = switchHi;
            }
            if (lo && hi)
            {
                KeySwitchRange range;
                range.lo = std::min (*lo, *hi);
                range.hi = std::max (*lo, *hi);
                range.defaultKey = std::clamp (defs.best() ? defs.best()->second : range.lo, range.lo, range.hi);
                inst.voice.keySwitch = range;
            }
        }
    }

    // Choke classes: every SFZ group number some region is turned off by.
    std::map<long long, int> classes;
    {
        for (const auto& m : mapped)
            if (m.part.offBy != 0 && ! classes.count (m.part.offBy))
            {
                if ((int) classes.size() >= maxChokeClasses)
                {
                    report.global (Severity::approximated, "dropped", "off_by", m.part.offBy, "more than 32 choke groups; the rest do not choke");
                    continue;
                }
                classes.emplace (m.part.offBy, (int) classes.size() + 1);
            }
    }

    // Groups: one per source group and distinct group-level settings.
    std::unordered_map<std::string, size_t> groupOf;
    std::map<int, int> partsOfScope;
    std::vector<GroupPart> parts;
    juce::Random random ((juce::int64) xxh64 (text.data(), text.size()));
    std::set<juce::String> taken;
    auto draw = [&] (IdKind kind)
    {
        auto id = drawId (kind, random, [&taken] (const juce::String& s) { return taken.count (s) > 0; });
        taken.insert (id);
        return id;
    };

    std::unordered_map<std::string, size_t> sampleIndex;
    int groupsDropped = 0;
    for (auto& m : mapped)
    {
        if (m.samplePath.isEmpty() && ! classes.count (m.part.chokeNumber) && ! classes.count (m.part.offBy))
        {
            report.region (Severity::unsupported, "dropped", "silent zone", m.region, "its choke groups are past the 32 Agate holds; left out");
            continue;
        }

        const auto key = partKey (m.part);
        auto it = groupOf.find (key);
        if (it == groupOf.end())
        {
            if ((int) inst.groups.size() >= maxGroups)
            {
                ++groupsDropped;
                continue;
            }

            Group g;
            g.id = draw (IdKind::group);
            const auto& scope = parsed.scopes[(size_t) m.part.scope];
            juce::String label;
            for (const char* which : { "group_label", "master_label", "global_label" })
                if (label.isEmpty())
                    for (auto def : scope.labelDefinitions)
                        if (parsed.definitions[(size_t) def].name == which)
                            label = sfz::toString (parsed.definitions[(size_t) def].value).trim();
            if (label.isEmpty())
                label = m.part.swLabel.isNotEmpty() ? m.part.swLabel : "Group " + juce::String (inst.groups.size() + 1);
            else if (m.part.swLabel.isNotEmpty())
                label << " · " << m.part.swLabel;

            const auto n = ++partsOfScope[m.part.scope];
            if (n > 1)
            {
                label << " · " << n;
                report.text (Severity::info, "split", "<group>", scope.file, scope.line,
                             "regions of one group differ in a group setting; split into Agate groups");
            }
            g.name = label;
            g.rules = m.part.rules;
            g.voiceLimit = m.part.voiceLimit;
            g.notePolyphony = m.part.notePolyphony;
            g.noteSelfMask = m.part.selfMask;
            g.crossfadeCurve = m.part.xfCurve;
            g.crossfadeSource = m.part.xfSource;
            g.crossfadeNumber = m.part.xfNumber;
            if (const auto c = classes.find (m.part.chokeNumber); m.part.chokeNumber != 0 && c != classes.end())
                g.choke.chokeClass = c->second;
            if (const auto c = classes.find (m.part.offBy); m.part.offBy != 0 && c != classes.end())
                g.choke.chokedBy = 1u << (c->second - 1);
            g.choke.fade = m.part.chokeFade;
            g.choke.fadeIsRelease = m.part.chokeRelease;

            it = groupOf.emplace (key, inst.groups.size()).first;
            inst.groups.push_back (std::move (g));
            parts.push_back (m.part);
        }

        auto zone = std::move (m.zone);
        zone.id = draw (IdKind::zone);
        if (m.samplePath.isNotEmpty())
        {
            const auto pathKey = m.samplePath.toStdString();
            auto s = sampleIndex.find (pathKey);
            if (s == sampleIndex.end())
            {
                SampleRef ref;
                ref.id = draw (IdKind::sample);
                const auto file = fileOf (m.samplePath);
                ref.name = file.getFileNameWithoutExtension();
                ref.path = juce::File::isAbsolutePath (m.samplePath) ? relativePath (file, folder) : m.samplePath;
                ref.absolutePath = file.getFullPathName();
                if (const auto h = headerOf (m.samplePath))
                {
                    ref.info = h->info;
                    if (options.fingerprints)
                        if (const auto fp = fingerprintOf (file))
                            ref.fingerprint = *fp;
                }
                else
                {
                    report.global (Severity::error, "missingSample", "sample", (long long) inst.samples.size(),
                                   "samples not found; their zones load silent");
                }
                s = sampleIndex.emplace (pathKey, inst.samples.size()).first;
                inst.samples.push_back (std::move (ref));
            }
            zone.sampleId = inst.samples[s->second].id;
            zone.name = inst.samples[s->second].name;
        }
        inst.groups[it->second].zones.push_back (std::move (zone));
    }
    if (groupsDropped > 0)
        report.global (Severity::approximated, "dropped", "<group>", 0, "more than 512 groups; the regions beyond are left out");

    // Matrix: a slot every group asks for is the instrument's; the rest are scoped to their group.
    {
        std::vector<std::pair<SlotRequest, std::vector<size_t>>> requests;
        for (size_t g = 0; g < parts.size(); ++g)
            for (const auto& s : parts[g].slots)
            {
                auto r = std::find_if (requests.begin(), requests.end(), [&s] (const auto& e) { return e.first == s; });
                if (r == requests.end())
                    requests.push_back ({ s, { g } });
                else if (r->second.back() != g)
                    r->second.push_back (g);
            }

        int dropped = 0;
        auto addSlot = [&] (const SlotRequest& s, const juce::String& scope)
        {
            if ((int) inst.matrix.size() >= numMatrixSlots)
            {
                ++dropped;
                return;
            }
            MatrixSlot slot;
            slot.id = draw (IdKind::slot);
            slot.scopeGroupId = scope;
            slot.source.source = s.source;
            slot.source.number = s.number;
            slot.source.invert = s.invert;
            slot.source.points = s.points;
            slot.via.source = s.via;
            slot.via.number = s.viaNumber;
            slot.target = s.target;
            slot.amount = s.amount;
            slot.amountAtViaMin = s.amountAtViaMin;
            inst.matrix.push_back (std::move (slot));
        };

        for (const auto& [request, groups] : requests)
        {
            if (groups.size() == inst.groups.size())
                addSlot (request, {});
            else
                for (auto g : groups)
                    addSlot (request, inst.groups[g].id);
        }
        if (dropped > 0)
            report.global (Severity::approximated, "dropped", "matrix", 0,
                           juce::String (dropped) + " modulations beyond the matrix's 24 slots are left out");

        // An LFO a slot uses whose rate no region sets is the spec's: a triangle at 0 Hz (Agate's lowest, 0.01 Hz), moved by its rate slots only.
        for (int l = 0; l < 3; ++l)
        {
            auto& ls = inst.voice.lfo[(size_t) l];
            const auto used = std::any_of (inst.matrix.begin(), inst.matrix.end(), [l] (const MatrixSlot& slot)
                                           { return slot.source.source == (ModSource) ((int) ModSource::lfo1 + l)
                                                 || slot.via.source == (ModSource) ((int) ModSource::lfo1 + l); });
            if (used && ls == LfoSettings())
            {
                ls.shape = LfoShape::triangle;
                ls.rateHz = 0.01f;
            }
        }
    }

    // Macros: the first eight CCs that drive slots and nothing else (rules and crossfades read the CC itself).
    {
        std::set<int> reserved { 1, 7, 10, 11, 64, 66, 67 };
        for (const auto& g : inst.groups)
        {
            for (const auto& cc : g.rules.cc)
                reserved.insert (cc.cc);
            if (g.crossfadeSource == CrossfadeSource::cc)
                reserved.insert (g.crossfadeNumber);
        }

        // Labelled CCs first, so an exported instrument's macros come back as macros.
        std::vector<int> macros;
        for (const bool labelledPass : { true, false })
            for (const auto& slot : inst.matrix)
                for (auto [source, number] : { std::make_pair (slot.source.source, slot.source.number), std::make_pair (slot.via.source, slot.via.number) })
                {
                    const auto label = labelCc.find (number);
                    const bool labelled = label != labelCc.end() && label->second.first.isNotEmpty();
                    if (source == ModSource::cc && labelled == labelledPass && ! reserved.count (number)
                        && std::find (macros.begin(), macros.end(), number) == macros.end() && (int) macros.size() < numMacros)
                        macros.push_back (number);
                }

        for (auto& slot : inst.matrix)
        {
            for (auto* src : { &slot.source.source, &slot.via.source })
            {
                auto& number = src == &slot.source.source ? slot.source.number : slot.via.number;
                if (*src != ModSource::cc)
                    continue;
                if (const auto it = std::find (macros.begin(), macros.end(), number); it != macros.end())
                {
                    *src = ModSource::macro;
                    number = (int) (it - macros.begin()) + 1;
                }
            }
        }

        for (size_t i = 0; i < macros.size(); ++i)
        {
            const auto cc = macros[i];
            const auto label = labelCc.find (cc);
            inst.macroNames[i] = label != labelCc.end() && label->second.first.isNotEmpty() ? label->second.first : "CC " + juce::String (cc);
            if (const auto set = setCc.find (cc); set != setCc.end())
                inst.globals.macros[i] = set->second.first / 127.0f * 100.0f;
            report.global (Severity::approximated, "macro", "label_ccN", cc,
                           "CCs that only drive modulation became macros, set from set_ccN; the host automates the macro, not the CC");
        }

        for (const auto& [cc, label] : labelCc)
            if (std::find (macros.begin(), macros.end(), cc) == macros.end())
                report.definition (Severity::info, "ignored", "label_ccN", label.second, "a CC label without a macro");

        // A macro holds its own CC's initial value; the other CCs' values wait in the extension.
        std::map<int, double> plainCc;
        for (const auto& [cc, value] : setCc)
            if (std::find (macros.begin(), macros.end(), cc) == macros.end())
                plainCc.emplace (cc, value.first);
        if (! plainCc.empty())
        {
            auto node = json::Node::object();
            for (const auto& [cc, value] : plainCc)
                node.add (std::to_string (cc), json::Node::number (value));
            auto sfzNode = json::Node::object();
            sfzNode.add ("setCc", std::move (node));
            auto text2 = json::print (sfzNode);
            // The bag keeps compact JSON.
            text2.erase (std::remove_if (text2.begin(), text2.end(), [] (char ch) { return ch == '\n' || ch == ' '; }), text2.end());
            inst.extensions.set ({}, "sfz", juce::String::fromUTF8 (text2.c_str()));
        }
    }

    // Engine validation: ranges and relations; its repairs join the report.
    validate (inst, [&report] (const ValidationIssue& issue)
    {
        report.global (validationSeverity (issue.code), issue.code, issue.what, (long long) std::hash<std::string>() (issue.where.toStdString()), issue.message);
    }, random);

    assignHandles (inst);

    read.report.items = report.items();
    read.report.groups = (int) inst.groups.size();
    read.report.zones = 0;
    for (const auto& g : inst.groups)
        read.report.zones += (int) g.zones.size();
    return read;
}

std::vector<std::pair<int, float>> sfzInitialCcValues (const Instrument& instrument)
{
    std::vector<std::pair<int, float>> values;
    const auto* entry = instrument.extensions.find ({}, "sfz");
    if (entry == nullptr)
        return values;

    const auto node = json::parse (entry->json.toStdString());
    if (! node || node->kind != json::Node::Kind::object)
        return values;

    for (const auto& member : node->members)
        if (member.key == "setCc" && member.value.kind == json::Node::Kind::object)
            for (const auto& cc : member.value.members)
            {
                const auto number = juce::String (cc.key).getIntValue();
                double value = 0.0;
                if (number < 0 || number > 127 || cc.value.kind != json::Node::Kind::scalar)
                    continue;
                json::parseDouble (cc.value.text, value);
                values.emplace_back (number, (float) std::clamp (value / 127.0, 0.0, 1.0));
            }
    return values;
}

} // namespace agate::formats
