// Gate 10, round trips (src/formats/NOTES.md, Round trips and the oracle; Export, SFZ): SFZ → Agate →
// SFZ → Agate, and Agate → SFZ → Agate, equal on the carried field set. The comparison is on what a
// voice hears, zone by zone: the projection below, not the data's layout, which a re-import may group
// differently (group splits, macros, slots folded into zones).

#include "dsp/engine/InstrumentModel.h"
#include "dsp/engine/Selection.h"
#include "formats/SfzExport.h"
#include "formats/SfzImport.h"
#include "formats/Multisample.h"
#include "formats/PackZip.h"
#include "formats/SoundFont.h"
#include "formats/SoundFontReader.h"
#include "support/ScratchFolder.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <sstream>

using namespace agate;
using namespace agate::engine;
using namespace agate::formats;

namespace
{
    const juce::File dataDir = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/sfz");

    /** What a zone plays, as a key of exact values and a list of values compared within a tolerance. */
    struct Projection
    {
        std::string key;
        std::vector<std::pair<std::string, double>> values;
    };

    std::string str (double x)
    {
        std::ostringstream s;
        s << x;
        return s.str();
    }

    std::string sourceName (const Instrument& inst, ModSource src, int number)
    {
        if (src == ModSource::cc)
            return "cc" + std::to_string (number);
        if (src == ModSource::macro)
            return "macro:" + inst.macroNames[(size_t) std::clamp (number, 1, numMacros) - 1].toStdString();
        return std::string (infoOf (src).id);
    }

    float baseTime (const Instrument& inst, int env, int t)
    {
        const auto& e = inst.voice.env[(size_t) env];
        if (env == 0 && t == 1) return inst.globals.ampAttack / 1000.0f;
        if (env == 0 && t == 3) return inst.globals.ampDecay / 1000.0f;
        if (env == 0 && t == 4) return inst.globals.ampRelease / 1000.0f;
        const float values[] { e.delay, e.attack, e.hold, e.decay, e.release };
        return values[t];
    }

    /** Choke classes renumbered in order of first use, counting only classes some group is choked by. */
    std::map<int, int> chokeNames (const Instrument& inst)
    {
        std::uint32_t used = 0;
        for (const auto& g : inst.groups)
            used |= g.choke.chokedBy;
        std::map<int, int> names;
        auto name = [&] (int c)
        {
            if (c > 0 && ((used >> (c - 1)) & 1u) != 0 && ! names.count (c))
                names.emplace (c, (int) names.size() + 1);
        };
        for (const auto& g : inst.groups)
        {
            name (g.choke.chokeClass);
            for (int c = 1; c <= 32; ++c)
                if ((g.choke.chokedBy >> (c - 1)) & 1u)
                    name (c);
        }
        return names;
    }

    std::vector<Projection> project (const Instrument& inst, std::vector<Projection>* instrumentLevel = nullptr)
    {
        std::vector<Projection> out;
        const auto chokes = chokeNames (inst);
        const auto& voice = inst.voice;

        if (instrumentLevel != nullptr)
        {
            Projection p;
            const auto table = velocityCurveTable (voice.velocityCurve);
            for (int v : { 1, 16, 32, 48, 64, 80, 96, 112, 127 })
                p.values.emplace_back ("velocity " + std::to_string (v), table[(size_t) v]);
            p.key += "bend " + std::to_string (voice.bendUp) + "/" + std::to_string (voice.bendDown);
            if (voice.keySwitch)
                p.key += " ks " + std::to_string (voice.keySwitch->lo) + "-" + std::to_string (voice.keySwitch->hi) + " default "
                       + std::to_string (voice.keySwitch->defaultKey);
            for (int f = 0; f < numFilters; ++f)
                p.key += " filter" + std::to_string (f) + " " + std::to_string ((int) voice.filters[(size_t) f].mode)
                       + (voice.filters[(size_t) f].slope24 ? "/24" : "/12");
            std::map<std::string, float> macros;
            for (const auto& s : inst.matrix)
                for (auto [src, number] : { std::make_pair (s.source.source, s.source.number), std::make_pair (s.via.source, s.via.number) })
                    if (src == ModSource::macro)
                        macros[sourceName (inst, src, number)] = inst.globals.macros[(size_t) std::clamp (number, 1, numMacros) - 1];
            for (const auto& [name, value] : macros)
                p.values.emplace_back (name, value);
            for (const auto& [cc, value] : sfzInitialCcValues (inst))
                p.values.emplace_back ("set_cc" + std::to_string (cc), value);

            const auto usedAsSource = [&inst] (ModSource first, int i)
            {
                return std::any_of (inst.matrix.begin(), inst.matrix.end(), [&] (const MatrixSlot& m)
                                    { return m.source.source == (ModSource) ((int) first + i) || m.via.source == (ModSource) ((int) first + i); });
            };
            for (int l = 0; l < numLfos; ++l)
                if (usedAsSource (ModSource::lfo1, l))
                {
                    const auto& lfo = voice.lfo[(size_t) l];
                    p.key += " lfo" + std::to_string (l + 1) + " shape " + std::to_string ((int) lfo.shape);
                    p.values.emplace_back ("lfo" + std::to_string (l + 1) + " rate", lfo.rateHz);
                    p.values.emplace_back ("lfo" + std::to_string (l + 1) + " delay", lfo.delay);
                    p.values.emplace_back ("lfo" + std::to_string (l + 1) + " fade", lfo.fade);
                }
            for (int f = 0; f < numFilters; ++f)
                if (voice.filters[(size_t) f].mode != FilterMode::off)
                {
                    p.values.emplace_back ("filter" + std::to_string (f) + " key track", voice.filters[(size_t) f].keyTrack);
                    p.key += " filter" + std::to_string (f) + " key centre " + std::to_string (voice.filters[(size_t) f].keyCenter);
                }
            for (int e = 0; e < numEnvelopes; ++e)
                if (e == 0 || usedAsSource (ModSource::env1, e))
                {
                    const auto& env = voice.env[(size_t) e];
                    p.values.emplace_back ("env" + std::to_string (e + 1) + " attack curve", env.attackCurve);
                    p.values.emplace_back ("env" + std::to_string (e + 1) + " decay curve", env.decayCurve);
                    p.values.emplace_back ("env" + std::to_string (e + 1) + " release curve", env.releaseCurve);
                }
            instrumentLevel->push_back (p);
        }

        for (const auto& g : inst.groups)
        {
            if (g.mute)
                continue;
            for (const auto& z : g.zones)
            {
                Projection p;
                std::ostringstream k;
                const auto* s = inst.findSample (z.sampleId);
                k << "sample " << (s != nullptr ? s->path.fromLastOccurrenceOf ("/", false, false).toStdString() : std::string ("-"));
                k << " keys " << z.keyLo << "-" << z.keyHi << " fades " << z.keyFadeIn << "/" << z.keyFadeOut;
                k << " vel " << z.velLo << "-" << z.velHi << " fades " << z.velFadeIn << "/" << z.velFadeOut;
                k << " xf " << (int) g.crossfadeSource << ":" << g.crossfadeNumber << ":"
                  << (z.keyFadeIn + z.keyFadeOut + z.velFadeIn + z.velFadeOut > 0 ? (int) g.crossfadeCurve : -1);
                k << " start " << z.start << " end " << z.end << (z.reverse ? " reverse" : "") << (z.oneShot ? " oneShot" : "");
                if (z.loop.mode != LoopMode::off && ! z.oneShot)
                    k << " loop " << (int) z.loop.mode << " " << z.loop.start << "-" << z.loop.end << " xf " << z.loop.crossfade
                      << (z.loop.playToEndOnRelease ? " toEnd" : "");
                k << " out " << (z.output >= 0 ? z.output : g.output);
                if (z.rrLength > 0)
                    k << " rr " << z.rrPosition << "/" << z.rrLength;
                else if (g.rules.roundRobin && g.rules.roundRobin->length > 1)
                    k << " rr " << g.rules.roundRobin->position << "/" << g.rules.roundRobin->length;
                k << " random " << z.randomLo << "-" << z.randomHi;

                const auto& r = g.rules;
                if (r.keySwitch)
                    k << " ks " << (int) r.keySwitch->mode << ":" << r.keySwitch->lo << "-" << r.keySwitch->hi;
                for (const auto& cc : r.cc)
                    k << " cc" << cc.cc << " " << cc.lo << "-" << cc.hi;
                if (r.channel)
                    k << " chan " << r.channel->lo << "-" << r.channel->hi;
                if (r.bend)
                    k << " bend " << r.bend->lo << "-" << r.bend->hi;
                if (r.tempo)
                    k << " bpm " << r.tempo->lo << "-" << r.tempo->hi;
                k << " trigger " << (int) r.trigger << (r.releaseIgnoresSustain ? " ignoresSustain" : "");
                p.values.emplace_back ("rt_decay", r.releaseDecay);

                const auto chokeClass = chokes.count (g.choke.chokeClass) ? chokes.at (g.choke.chokeClass) : 0;
                k << " choke " << chokeClass << " by";
                for (int c = 1; c <= 32; ++c)
                    if ((g.choke.chokedBy >> (c - 1)) & 1u)
                        k << " " << chokes.at (c);
                if (g.choke.chokedBy != 0)
                {
                    k << (g.choke.fadeIsRelease ? " release" : "");
                    if (! g.choke.fadeIsRelease)
                        p.values.emplace_back ("choke fade", g.choke.fade);
                }
                k << " voices " << g.voiceLimit << "/" << g.notePolyphony << (g.noteSelfMask ? "" : " noSelfMask");

                // Pitch at both ends of the range, with constant pitch slots folded in.
                double constant = 0.0;
                std::vector<std::string> slots;
                for (const auto& slot : inst.matrix)
                {
                    if (slot.bypass || (slot.scopeGroupId.isNotEmpty() && slot.scopeGroupId != g.id))
                        continue;
                    if (slot.source.source == ModSource::constant && slot.target == ModTarget::pitch && slot.via.source == ModSource::none)
                    {
                        constant += slot.amount;
                        continue;
                    }
                    std::ostringstream d;
                    d << sourceName (inst, slot.source.source, slot.source.number) << (slot.source.invert ? "~" : "");
                    for (const auto& [x, y] : slot.source.points)
                        d << " (" << x << "," << y << ")";
                    d << " via " << sourceName (inst, slot.via.source, slot.via.number) << " → " << infoOf (slot.target).id;
                    d << " amount " << std::lround (slot.amount * 1000.0) << " at via min " << std::lround (slot.amountAtViaMin * 1000.0);
                    slots.push_back (d.str());
                }
                std::sort (slots.begin(), slots.end());
                for (const auto& d : slots)
                    k << " | " << d;

                for (int key : { z.keyLo, z.keyHi })
                    p.values.emplace_back ("pitch at " + std::to_string (key),
                                           (key - z.rootKey) * z.pitchTracking + z.fineTune / 100.0 + constant);
                const auto level = (z.levelDb <= silenceDb || g.levelDb <= silenceDb) ? -144.0 : (double) z.levelDb + g.levelDb;
                for (int key : { z.keyLo, z.keyHi })
                    p.values.emplace_back ("level at " + std::to_string (key),
                                           std::max (-144.0, level + z.keyScaleDbPerOct * (key - z.rootKey) / 12.0));
                p.values.emplace_back ("pan", std::clamp (z.pan + g.pan, -1.0f, 1.0f));

                for (int e = 0; e < numEnvelopes; ++e)
                {
                    if (e > 0)
                    {
                        const bool used = std::any_of (inst.matrix.begin(), inst.matrix.end(), [e] (const MatrixSlot& m)
                                                       { return m.source.source == (ModSource) ((int) ModSource::env1 + e); });
                        if (! used)
                            continue;
                    }
                    static constexpr float timeMax[] { 10.0f, 20.0f, 10.0f, 20.0f, 20.0f };
                    for (int t = 0; t < 5; ++t)
                        p.values.emplace_back ("env" + std::to_string (e + 1) + " time " + std::to_string (t),
                                               std::clamp (baseTime (inst, e, t) + g.offsets.envTime[(size_t) e][(size_t) t]
                                                               + z.offsets.envTime[(size_t) e][(size_t) t],
                                                           0.0f, timeMax[t]));
                    const auto sustain = e == 0 ? inst.globals.ampSustain / 100.0f : voice.env[(size_t) e].sustain;
                    p.values.emplace_back ("env" + std::to_string (e + 1) + " sustain",
                                           std::clamp (sustain + g.offsets.envSustain[(size_t) e] + z.offsets.envSustain[(size_t) e], 0.0f, 1.0f));
                }
                for (int f = 0; f < numFilters; ++f)
                {
                    if (voice.filters[(size_t) f].mode == FilterMode::off)
                        continue;
                    const auto hz = std::clamp (inst.globals.filterCutoff[(size_t) f], 20.0f, 20000.0f)
                                  * std::exp2 ((g.offsets.cutoff[(size_t) f] + z.offsets.cutoff[(size_t) f]) / 12.0f);
                    p.values.emplace_back ("cutoff" + std::to_string (f) + " octaves", std::log2 (std::clamp (hz, 20.0f, 20000.0f)));
                    p.values.emplace_back ("resonance" + std::to_string (f),
                                           std::clamp (inst.globals.filterResonance[(size_t) f] / 100.0f + g.offsets.resonance[(size_t) f]
                                                           + z.offsets.resonance[(size_t) f],
                                                       0.0f, 1.0f));
                }

                p.key = k.str();
                out.push_back (std::move (p));
            }
        }
        std::stable_sort (out.begin(), out.end(), [] (const auto& a, const auto& b) { return a.key < b.key; });
        return out;
    }

    /** Every difference between two projections, as text; empty when they agree. */
    std::vector<std::string> compare (const std::vector<Projection>& a, const std::vector<Projection>& b, double tolerance = 2.0e-3)
    {
        std::vector<std::string> diffs;
        if (a.size() != b.size())
            diffs.push_back ("zone count " + std::to_string (a.size()) + " vs " + std::to_string (b.size()));
        for (size_t i = 0; i < std::min (a.size(), b.size()) && diffs.size() < 20; ++i)
        {
            if (a[i].key != b[i].key)
            {
                diffs.push_back ("zone " + std::to_string (i) + "\n  " + a[i].key + "\n  " + b[i].key);
                continue;
            }
            for (size_t j = 0; j < a[i].values.size(); ++j)
            {
                if (j >= b[i].values.size() || a[i].values[j].first != b[i].values[j].first)
                {
                    diffs.push_back ("zone " + std::to_string (i) + " value set differs at " + a[i].values[j].first);
                    break;
                }
                const auto x = a[i].values[j].second, y = b[i].values[j].second;
                if (std::abs (x - y) > tolerance * std::max (1.0, std::abs (x)))
                    diffs.push_back ("zone " + std::to_string (i) + " " + a[i].values[j].first + ": " + str (x) + " vs " + str (y) + "\n  "
                                     + a[i].key);
            }
        }
        return diffs;
    }

    std::vector<std::string> compareInstruments (const Instrument& a, const Instrument& b)
    {
        std::vector<Projection> ia, ib;
        auto za = project (a, &ia);
        auto zb = project (b, &ib);
        auto diffs = compare (ia, ib);
        const auto zones = compare (za, zb);
        diffs.insert (diffs.end(), zones.begin(), zones.end());
        return diffs;
    }

    SfzImportOptions noSamples()
    {
        SfzImportOptions o;
        o.fingerprints = false;
        o.sampleReader = [] (const juce::File&) { return std::nullopt; };
        return o;
    }

    /** Export beside the original, so sample paths stay relative to the same folder, and import again. */
    DocumentRead reimport (const Instrument& inst, const juce::File& sfzFile, const SfzImportOptions& options, SfzExport* exported = nullptr)
    {
        const auto out = exportSfz (inst, sfzFile.getSiblingFile ("roundtrip.sfz"));
        if (exported != nullptr)
            *exported = out;
        return importSfzText (out.text, sfzFile.getSiblingFile ("roundtrip.sfz"), options);
    }
}

TEST_CASE ("SFZ round trip: import, export, import, equal on the carried fields", "[sfz][roundtrip][gates]")
{
    SfzImportOptions options;
    options.fingerprints = false;
    for (const auto* file : { "feature/feature.sfz", "ganjo/ganjo.sfz", "cowsynth/cowsynth_baggy.sfz", "cowsynth/cowsynth_fancy_pad.sfz",
                              "virtuosity_drums/Programs/01-basic-kit.sfz", "virtuosity_drums/Programs/02-full-kit.sfz",
                              "frankensnare/Programs/05-14x5maplebrush.sfz", "frankensnare/Programs/13-20x6poplarbrush.sfz",
                              "frankensnare/Programs/99-extras.sfz", "frankensnare/Programs/30-zigguratlev2.sfz" })
    {
        INFO (file);
        const auto sfzFile = dataDir.getChildFile (file);
        const auto first = importSfz (sfzFile, options);
        REQUIRE (first.result.wasOk());
        SfzExport exported;
        const auto second = reimport (first.instrument, sfzFile, options, &exported);
        REQUIRE (second.result.wasOk());
        // AGATE_SFZ_DUMP=<folder> keeps each export for reading.
        if (const auto* dump = std::getenv ("AGATE_SFZ_DUMP"))
            juce::File (dump).getChildFile (juce::String (file).replaceCharacter ('/', '_')).replaceWithText (exported.text);
        const auto diffs = compareInstruments (first.instrument, second.instrument);
        for (const auto& d : diffs)
            FAIL_CHECK (d);
        CHECK (second.report.find ("syntaxError") == nullptr);

        // A second round from the re-import projects the same again.
        CHECK (compare (project (second.instrument), project (reimport (second.instrument, sfzFile, options).instrument)).empty());
    }
}

//==============================================================================
namespace
{
    /** A random instrument over the fields SFZ carries (src/formats/NOTES.md, Export, SFZ). */
    Instrument carriedInstrument (std::uint32_t seed)
    {
        std::mt19937 rng (seed);
        auto uni = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
        auto real = [&] (float lo, float hi) { return std::uniform_real_distribution<float> (lo, hi) (rng); };
        auto coin = [&] (double p = 0.5) { return std::bernoulli_distribution (p) (rng); };
        auto q = [] (float x, float step) { return std::round (x / step) * step; };

        Instrument inst;
        inst.meta.name = "Generated " + juce::String (seed);
        juce::Random ids ((juce::int64) seed);
        std::set<juce::String> taken;
        auto draw = [&] (IdKind kind)
        {
            auto id = drawId (kind, ids, [&taken] (const juce::String& s) { return taken.count (s) > 0; });
            taken.insert (id);
            return id;
        };

        const auto folder = dataDir.getChildFile ("generated");
        for (int i = 0; i < 6; ++i)
        {
            SampleRef s;
            s.id = draw (IdKind::sample);
            s.name = "tone " + juce::String (i);
            s.path = "samples/tone " + juce::String (i) + ".wav";
            s.absolutePath = folder.getChildFile (s.path).getFullPathName();
            s.info = SampleInfo { .frames = 480000, .rate = 48000.0, .channels = 1, .bits = 16, .format = "wav" };
            inst.samples.push_back (s);
        }

        auto& g = inst.globals;
        g.ampAttack = q (real (0.0f, 200.0f), 1.0f);
        g.ampDecay = q (real (10.0f, 2000.0f), 1.0f);
        g.ampSustain = q (real (0.0f, 100.0f), 1.0f);
        g.ampRelease = q (real (5.0f, 3000.0f), 1.0f);
        const bool filtered = coin();
        if (filtered)
        {
            inst.voice.filters[0].mode = coin() ? FilterMode::lowpass : FilterMode::highpass;
            inst.voice.filters[0].slope24 = coin();
            g.filterCutoff[0] = q (real (200.0f, 15000.0f), 1.0f);
            g.filterResonance[0] = q (real (0.0f, 80.0f), 1.0f);
            inst.voice.filters[0].keyTrack = q (real (0.0f, 1.0f), 0.01f);
        }
        if (coin())
            inst.voice.velocityCurve.points = { { 1.0f, 0.1f }, { 64.0f, q (real (0.2f, 0.9f), 0.01f) }, { 127.0f, 1.0f } };
        else
            inst.voice.velocityCurve.preset = coin() ? VelocityPreset::linear : VelocityPreset::square;
        inst.voice.bendUp = uni (0, 12);
        inst.voice.bendDown = uni (0, 12);

        std::vector<int> classes;
        const auto groups = uni (2, 6);
        for (int gi = 0; gi < groups; ++gi)
        {
            Group grp;
            grp.id = draw (IdKind::group);
            grp.name = "Group " + juce::String (gi + 1);
            grp.levelDb = q (real (-12.0f, 6.0f), 0.1f);
            grp.pan = q (real (-0.5f, 0.5f), 0.01f);
            grp.output = uni (0, 3);
            grp.crossfadeCurve = coin() ? CrossfadeCurve::equalPower : CrossfadeCurve::linearGain;
            if (coin (0.2))
            {
                grp.crossfadeSource = CrossfadeSource::cc;
                grp.crossfadeNumber = uni (2, 5);
            }
            if (coin (0.3))
                grp.rules.cc.push_back ({ 64, uni (0, 63), uni (64, 127) });
            if (coin (0.2))
                grp.rules.channel = IntRange { uni (1, 8), uni (8, 16) };
            if (coin (0.2))
                grp.rules.tempo = FloatRange { (float) uni (40, 100), (float) uni (100, 200) };
            if (coin (0.2))
                grp.rules.bend = FloatRange { -1.0f, 0.0f };
            const auto trig = uni (0, 5);
            if (trig == 1)
            {
                grp.rules.trigger = Trigger::release;
                grp.rules.releaseIgnoresSustain = coin();
                grp.rules.releaseDecay = q (real (0.0f, 10.0f), 0.1f);
            }
            else if (trig == 2)
                grp.rules.trigger = Trigger::first;
            else if (trig == 3)
                grp.rules.trigger = Trigger::legato;
            if (coin (0.4))
            {
                grp.choke.chokeClass = uni (1, 4);
                if (coin())
                    grp.choke.chokedBy = 1u << (uni (1, 4) - 1);
                grp.choke.fadeIsRelease = coin (0.3);
                grp.choke.fade = q (real (0.002f, 0.2f), 0.001f);
            }
            if (coin (0.2))
                grp.voiceLimit = uni (1, 16);
            if (coin (0.2))
                grp.notePolyphony = uni (1, 8);
            grp.noteSelfMask = ! coin (0.1);
            if (coin (0.3))
                grp.offsets.envTime[0][1] = q (real (0.0f, 0.5f), 0.001f);

            const auto zones = uni (1, 8);
            for (int zi = 0; zi < zones; ++zi)
            {
                Zone z;
                z.id = draw (IdKind::zone);
                z.sampleId = inst.samples[(size_t) uni (0, 5)].id;
                z.keyLo = uni (0, 100);
                z.keyHi = std::min (127, z.keyLo + uni (0, 20));
                z.rootKey = uni (z.keyLo, z.keyHi);
                z.velLo = uni (1, 64);
                z.velHi = uni (z.velLo, 127);
                if (z.keyHi - z.keyLo >= 4 && coin (0.3))
                {
                    z.keyFadeIn = uni (0, 2);
                    z.keyFadeOut = uni (0, 2);
                }
                if (z.velHi - z.velLo >= 10 && coin (0.3))
                {
                    z.velFadeIn = uni (0, 4);
                    z.velFadeOut = uni (0, 4);
                }
                z.fineTune = q (real (-50.0f, 50.0f), 0.1f);
                z.levelDb = q (real (-20.0f, 6.0f), 0.1f);
                z.pan = q (real (-0.5f, 0.5f), 0.01f);
                if (coin (0.2))
                    z.keyScaleDbPerOct = q (real (-6.0f, 6.0f), 0.1f);
                if (coin (0.2))
                    z.pitchTracking = coin() ? 0.0f : 0.5f;
                z.reverse = coin (0.1);
                if (coin (0.3))
                {
                    z.start = uni (0, 1000);
                    z.anchor = z.start;
                }
                if (coin (0.3))
                    z.end = z.start + uni (2000, 100000);
                if (coin (0.4))
                {
                    z.loop.mode = (LoopMode) uni (1, 3);
                    z.loop.start = z.start + uni (0, 1000);
                    z.loop.end = z.loop.start + uni (100, 1000);
                    if (z.end != endOfSample)
                        z.end = std::max (z.end, z.loop.end);
                    z.loop.crossfade = std::min<std::int64_t> (uni (0, 4) * 48, z.loop.start - z.start);
                    z.loop.playToEndOnRelease = coin();
                }
                else
                    z.oneShot = coin (0.3);
                if (coin (0.2))
                {
                    z.rrLength = uni (2, 4);
                    z.rrPosition = uni (1, z.rrLength);
                }
                if (coin (0.2))
                {
                    z.randomLo = q (real (0.0f, 0.5f), 0.01f);
                    z.randomHi = q (real (0.5f, 1.0f), 0.01f);
                }
                if (coin (0.3))
                {
                    z.offsets.envTime[0][4] = q (real (0.0f, 1.0f), 0.001f);
                    z.offsets.envSustain[0] = q (real (-0.2f, 0.0f), 0.01f);
                }
                if (filtered && coin (0.3))
                    z.offsets.cutoff[0] = q (real (-12.0f, 0.0f), 0.5f);
                grp.zones.push_back (z);
            }
            inst.groups.push_back (grp);
        }

        // Slots of the kinds SFZ carries, unscoped and scoped.
        auto slot = [&] (ModSource src, int number, ModTarget target, float amount, const Group* scope = nullptr)
        {
            MatrixSlot s;
            s.id = draw (IdKind::slot);
            s.source.source = src;
            s.source.number = number;
            s.target = target;
            s.amount = amount;
            if (scope != nullptr)
                s.scopeGroupId = scope->id;
            inst.matrix.push_back (s);
            return &inst.matrix.back();
        };
        slot (ModSource::macro, 1, ModTarget::volume, q (real (-12.0f, 0.0f), 0.1f));
        inst.macroNames[0] = "Dynamics";
        inst.globals.macros[0] = 50.0f;
        if (coin())
            slot (ModSource::cc, 1, ModTarget::pitch, q (real (-2.0f, 2.0f), 0.01f), &inst.groups[0]);
        if (filtered)
            slot (ModSource::velocity, 0, ModTarget::filter1Cutoff, q (real (0.0f, 24.0f), 0.1f));
        if (coin())
        {
            inst.voice.lfo[1].rateHz = q (real (1.0f, 8.0f), 0.1f);
            inst.voice.lfo[1].shape = LfoShape::triangle;
            auto* vib = slot (ModSource::lfo2, 0, ModTarget::pitch, q (real (0.1f, 0.5f), 0.01f), &inst.groups.back());
            vib->via.source = ModSource::macro;
            vib->via.number = 2;
            vib->amountAtViaMin = 0.05f;
            inst.macroNames[1] = "Vibrato";
        }
        if (coin())
        {
            auto* inv = slot (ModSource::macro, 3, ModTarget::level, -1.0f);
            inv->source.invert = true;
            inst.macroNames[2] = "Mic";
            inst.globals.macros[2] = 100.0f;
        }
        slot (ModSource::constant, 0, ModTarget::pitch, -12.0f, &inst.groups[0]);

        validate (inst, [] (const ValidationIssue&) {}, ids);
        assignHandles (inst);
        return inst;
    }
}

TEST_CASE ("SFZ round trip: an Agate instrument exports and imports equal on the carried fields, with nothing reported lost",
           "[sfz][roundtrip][export][gates]")
{
    const auto sfzFile = dataDir.getChildFile ("generated/generated.sfz");
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
    {
        INFO ("seed " << seed);
        const auto inst = carriedInstrument (seed);
        SfzExport exported;
        const auto back = reimport (inst, sfzFile, noSamples(), &exported);
        REQUIRE (back.result.wasOk());
        for (const auto& item : exported.report)
            if (item.severity != ReportItem::Severity::info)
                FAIL_CHECK ("export reported " << item.code << " " << item.what << ": " << item.message);
        const auto diffs = compareInstruments (inst, back.instrument);
        for (const auto& d : diffs)
            FAIL_CHECK (d << "\n" << exported.text.substr (0, 4000));
        if (! diffs.empty())
            break;
    }
}

TEST_CASE ("SFZ export: what SFZ cannot hold is listed in the export report", "[sfz][export]")
{
    auto inst = carriedInstrument (7);
    inst.voice.drive = 0.5f;
    inst.voice.lfo[3].rateHz = 3.0f;
    inst.groups[0].zones[0].fadeIn = 100;
    inst.groups[0].mute = true;
    inst.groups[0].rules.releaseVelocity = ReleaseVelocity::release;
    MatrixSlot s;
    s.id = "m0000beef";
    s.source.source = ModSource::aftertouch;
    s.target = ModTarget::drive;
    s.amount = 0.5f;
    inst.matrix.push_back (s);

    const auto out = exportSfz (inst, dataDir.getChildFile ("generated/generated.sfz"));
    std::set<std::string> lost;
    for (const auto& item : out.report)
        lost.insert (item.what.toStdString());
    for (const auto* what : { "drive", "lfo4", "zone fades", "mute, solo", "release velocity", "matrix slot" })
    {
        INFO (what);
        CHECK (lost.count (what) == 1);
    }
}

TEST_CASE ("SFZ export: written text is plain, parses without errors and holds the opcodes", "[sfz][export]")
{
    const auto inst = carriedInstrument (3);
    const auto out = exportSfz (inst, dataDir.getChildFile ("generated/generated.sfz"));
    CHECK (out.text.find ("<global>") != std::string::npos);
    CHECK (out.text.find ("<group>") != std::string::npos);
    CHECK (out.text.find ("<region>") != std::string::npos);
    CHECK (out.text.find ("sample=samples/tone") != std::string::npos);
    CHECK (out.text.find ('\r') == std::string::npos);
    const auto parsed = sfz::parse (out.text, dataDir.getChildFile ("generated/generated.sfz"), [] (const juce::File&) { return std::nullopt; });
    for (const auto& item : parsed.items)
        FAIL_CHECK (item.code << " " << item.what);
}

TEST_CASE ("SFZ writeSfz collects samples beside the file and reads back", "[sfz][export]")
{
    const agate::testing::ScratchFolder scratch ("agate-sfz-export");
    const auto& dir = scratch.getFolder();
    const auto src = dataDir.getChildFile ("feature/feature.sfz");
    SfzImportOptions options;
    options.fingerprints = false;
    const auto first = importSfz (src, options);
    REQUIRE (first.result.wasOk());

    // Leave out the zone whose sample is missing: collecting needs every file.
    auto inst = first.instrument;
    for (auto& g : inst.groups)
        std::erase_if (g.zones, [&] (const Zone& z)
                       {
                           const auto* s = inst.findSample (z.sampleId);
                           return s != nullptr && ! juce::File (s->absolutePath).existsAsFile();
                       });

    SfzExportOptions exportOptions;
    exportOptions.collectSamples = true;
    const auto target = dir.getChildFile ("Feature copy.sfz");
    std::vector<ReportItem> report;
    const auto result = writeSfz (inst, target, exportOptions, &report);
    REQUIRE (result.wasOk());
    CHECK (target.existsAsFile());
    CHECK (dir.getChildFile ("Feature copy Samples/tone_plain.wav").existsAsFile());
    CHECK (dir.getChildFile ("Feature copy Samples/tone_loop.wav").existsAsFile());

    const auto back = importSfz (target, options);
    REQUIRE (back.result.wasOk());
    CHECK (back.report.find ("missingSample") == nullptr);
    CHECK (compare (project (inst), project (back.instrument)).empty());
}

TEST_CASE ("SFZ export: samples inside a SoundFont or a zip are written as WAVs, never the container", "[sfz][export][gates]")
{
    const agate::testing::ScratchFolder scratch ("agate-sfz-container");
    const auto& dir = scratch.getFolder();
    zip::setCacheRoot (dir.getChildFile ("cache"));
    const auto formatsDir = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats");

    for (const auto collect : { false, true })
    {
        INFO ((collect ? "collecting" : "not collecting"));

        // A SoundFont preset, and Toy Xylophone played from inside its .multisample.
        const auto bank = formatsDir.getChildFile ("soundfont/features.sf2");
        const auto sf2 = importSoundFont (bank, 0);
        REQUIRE (sf2.result.wasOk());
        const auto xylophone = multisample::importFile (formatsDir.getChildFile ("multisample/Toy Xylophone.multisample"));
        REQUIRE (xylophone.result.wasOk());

        for (const auto* source : { &sf2.instrument, &xylophone.instrument })
        {
            const auto target = dir.getChildFile (juce::String (collect ? "c-" : "p-") + (source == &sf2.instrument ? "Bank.sfz" : "Xylo.sfz"));
            SfzExportOptions options;
            options.collectSamples = collect;
            const auto out = exportSfz (*source, target, options);
            CHECK (out.text.find (".sf2") == std::string::npos);
            CHECK (out.text.find (".multisample") == std::string::npos);
            CHECK (out.copies.empty());
            CHECK_FALSE (out.decodes.empty());
            CHECK (std::any_of (out.report.begin(), out.report.end(), [] (const ReportItem& i) { return i.what == "containerSample"; }));

            REQUIRE (writeSfz (*source, target, options).wasOk());
            for (const auto& [sample, file] : out.decodes)
            {
                INFO (file.getFullPathName());
                CHECK (file.hasFileExtension ("wav"));
                CHECK (file.existsAsFile());
            }

            // Read back: every zone finds its WAV, and the first one holds the container's frames to the bit.
            SfzImportOptions importOptions;
            importOptions.fingerprints = false;
            const auto back = importSfz (target, importOptions);
            REQUIRE (back.result.wasOk());
            CHECK (back.report.find ("missingSample") == nullptr);

            const auto& [first, wav] = out.decodes.front();
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> written (formats.createReaderFor (wav));
            REQUIRE (written != nullptr);
            juce::AudioBuffer<float> a ((int) written->numChannels, (int) written->lengthInSamples);
            written->read (&a, 0, a.getNumSamples(), 0, true, true);

            juce::AudioBuffer<float> b;
            if (first.container.type == SampleContainer::Type::sf2)
            {
                auto reader = openSoundFontSample (bank, first.container.index, first.container.pair);
                REQUIRE (reader != nullptr);
                b.setSize (std::min (2, reader->numChannels), (int) reader->lengthInFrames);
                REQUIRE (reader->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples()) == b.getNumSamples());
            }
            else
            {
                std::unique_ptr<juce::AudioFormatReader> original (formats.createReaderFor (zip::openArchiveEntry (juce::File (first.absolutePath), first.container.entry)));
                REQUIRE (original != nullptr);
                b.setSize ((int) original->numChannels, (int) original->lengthInSamples);
                original->read (&b, 0, b.getNumSamples(), 0, true, true);
            }
            REQUIRE (a.getNumSamples() == b.getNumSamples());
            REQUIRE (a.getNumChannels() == b.getNumChannels());
            int different = 0;
            std::string firstDifference;
            for (int c = 0; c < a.getNumChannels(); ++c)
                for (int i = 0; i < a.getNumSamples(); ++i)
                    if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i)) && different++ == 0)
                        firstDifference = std::to_string (c) + ":" + std::to_string (i) + " " + std::to_string (a.getSample (c, i)) + " against "
                                        + std::to_string (b.getSample (c, i)) + " (" + std::to_string (written->bitsPerSample) + " bits)";
            INFO ((first.container.type == SampleContainer::Type::sf2 ? "SoundFont " : "zip ") << firstDifference);
            CHECK (different == 0);
        }
    }

    zip::setCacheRoot ({});
}

TEST_CASE ("SFZ export: a name with SFZ syntax in it is written so it reads back as one label", "[sfz][export]")
{
    auto inst = carriedInstrument (5);
    inst.groups[0].name = "Soft hivel=40";
    if (inst.groups.size() > 1)
        inst.groups[1].name = "Strings <legato> // x";
    const auto file = dataDir.getChildFile ("generated/generated.sfz");
    const auto out = exportSfz (inst, file);
    CHECK (std::any_of (out.report.begin(), out.report.end(), [] (const ReportItem& i) { return i.what == "label"; }));

    const auto parsed = sfz::parse (out.text, file, [] (const juce::File&) { return std::nullopt; });
    for (const auto& item : parsed.items)
        FAIL_CHECK (item.code << " " << item.what);

    const auto back = reimport (inst, file, noSamples(), nullptr);
    REQUIRE (back.result.wasOk());
    CHECK (back.report.find ("unknownKey") == nullptr);
    for (const auto& d : compareInstruments (inst, back.instrument))
        FAIL_CHECK (d);
}
