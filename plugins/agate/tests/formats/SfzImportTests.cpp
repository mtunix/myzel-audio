// SFZ import mapping (src/formats/NOTES.md, Import, SFZ, Mapping): the generated feature file's regions
// against expectations written from the mapping table, the committed CC0 libraries' mapping tables
// with their samples missing, and the oracle's replacement checks for those libraries.

#include "dsp/engine/InstrumentModel.h"
#include "formats/SfzImport.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace agate;
using namespace agate::engine;
using namespace agate::formats;
using Catch::Approx;

namespace
{
    const juce::File dataDir = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/sfz");

    DocumentRead importFeature()
    {
        SfzImportOptions options;
        options.fingerprints = false;
        return importSfz (dataDir.getChildFile ("feature/feature.sfz"), options);
    }

    struct Found
    {
        const Group* group = nullptr;
        const Zone* zone = nullptr;
    };

    /** The zones whose key range starts at `key`, in document order. */
    std::vector<Found> zonesAt (const Instrument& inst, int keyLo)
    {
        std::vector<Found> found;
        for (const auto& g : inst.groups)
            for (const auto& z : g.zones)
                if (z.keyLo == keyLo)
                    found.push_back ({ &g, &z });
        return found;
    }

    Found zoneAt (const Instrument& inst, int keyLo)
    {
        const auto found = zonesAt (inst, keyLo);
        REQUIRE (found.size() == 1);
        return found[0];
    }

    std::vector<const MatrixSlot*> slotsOf (const Instrument& inst, const Group& g)
    {
        std::vector<const MatrixSlot*> slots;
        for (const auto& s : inst.matrix)
            if (s.scopeGroupId == g.id)
                slots.push_back (&s);
        return slots;
    }

    const MatrixSlot* slotFor (const Instrument& inst, const Group& g, ModTarget target, ModSource source)
    {
        for (const auto* s : slotsOf (inst, g))
            if (s->target == target && s->source.source == source)
                return s;
        return nullptr;
    }

    int macroOf (const Instrument& inst, const juce::String& name)
    {
        for (int i = 0; i < numMacros; ++i)
            if (inst.macroNames[(size_t) i] == name)
                return i + 1;
        return 0;
    }
}

TEST_CASE ("SFZ feature file: instrument-level values", "[sfz][import]")
{
    const auto read = importFeature();
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;

    CHECK (inst.meta.name == "feature");
    CHECK (inst.globals.ampAttack == Approx (10.0f));
    CHECK (inst.globals.ampDecay == Approx (500.0f));
    CHECK (inst.globals.ampSustain == Approx (80.0f));
    CHECK (inst.globals.ampRelease == Approx (300.0f));
    CHECK (inst.voice.filters[0].mode == FilterMode::lowpass);
    CHECK_FALSE (inst.voice.filters[0].slope24);
    CHECK (inst.globals.filterCutoff[0] == Approx (8000.0f));
    CHECK (inst.globals.filterResonance[0] == Approx (10.0f).margin (0.01));
    CHECK (inst.voice.filters[0].keyTrack == Approx (0.5f));
    CHECK (inst.voice.filters[0].keyCenter == 48);
    CHECK (inst.voice.filters[1].mode == FilterMode::off);
    CHECK (inst.voice.bendUp == 12);
    CHECK (inst.voice.bendDown == 12);
    REQUIRE (inst.voice.keySwitch.has_value());
    CHECK (inst.voice.keySwitch->lo == 24);
    CHECK (inst.voice.keySwitch->hi == 26);
    CHECK (inst.voice.keySwitch->defaultKey == 25);

    // amp_velcurve_64=0.3 under amp_veltrack 100: (1, 0.3/64), (64, 0.3), (127, 1).
    const auto& vc = inst.voice.velocityCurve;
    REQUIRE (vc.points.size() == 3);
    CHECK (juce::exactlyEqual (vc.points[0].first, 1.0f));
    CHECK (vc.points[0].second == Approx (0.3f / 64.0f));
    CHECK (juce::exactlyEqual (vc.points[1].first, 64.0f));
    CHECK (vc.points[1].second == Approx (0.3f));
    CHECK (juce::exactlyEqual (vc.points[2].first, 127.0f));
    CHECK (vc.points[2].second == Approx (1.0f));

    // set_ccN: the CCs left as CCs keep theirs for the processor; the macros take their own.
    const auto ccs = sfzInitialCcValues (inst);
    REQUIRE (ccs.size() == 1);
    CHECK (ccs.begin()->first == 7);
    CHECK (ccs.begin()->second == Approx (100.0f / 127.0f));
    const auto brightness = macroOf (inst, "Brightness");
    const auto mic = macroOf (inst, "Mic");
    REQUIRE (brightness > 0);
    REQUIRE (mic > 0);
    CHECK (inst.globals.macros[(size_t) brightness - 1] == Approx (50.0f));
    CHECK (inst.globals.macros[(size_t) mic - 1] == Approx (100.0f));

    CHECK (read.report.format == "sfz");
    CHECK (read.report.groups == (int) inst.groups.size());
}

TEST_CASE ("SFZ feature file: zones, keys, pitch, levels and positions", "[sfz][import]")
{
    const auto read = importFeature();
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;

    {
        const auto [g, z] = zoneAt (inst, 60);
        CHECK (g->name == "Plain");
        CHECK (z->keyHi == 60);
        CHECK (z->rootKey == 60);
        CHECK (z->fineTune == Approx (10.0f));
        CHECK (z->levelDb == Approx (-3.0f));
        CHECK (z->pan == Approx (0.2f));
        CHECK (z->start == 100);
        CHECK (z->end == 10000);
        CHECK (z->loop.mode == LoopMode::off);
        const auto* s = inst.findSample (z->sampleId);
        REQUIRE (s != nullptr);
        CHECK (s->path == "samples/tone_plain.wav");
        REQUIRE (s->info.has_value());
        CHECK (s->info->frames == 12000);
        CHECK (juce::exactlyEqual (s->info->rate, 48000.0));
    }
    {
        // pitch_keycenter=sample and the file's loop (smpl: unity 69, loop 1000 … 2999 inclusive).
        const auto [g, z] = zoneAt (inst, 61);
        CHECK (z->keyHi == 62);
        CHECK (z->rootKey == 69);
        CHECK (z->loop.mode == LoopMode::forward);
        CHECK (z->loop.start == 1000);
        CHECK (z->loop.end == 3000);
        CHECK_FALSE (z->loop.playToEndOnRelease);
    }
    {
        const auto [g, z] = zoneAt (inst, 63);
        CHECK (z->loop.mode == LoopMode::alternate);
        CHECK (z->loop.playToEndOnRelease);
        CHECK (z->loop.start == 1000);
        CHECK (z->loop.end == 3000);
        CHECK (z->loop.crossfade == 480);
    }
    {
        // transpose=12 tune=-150 at 100 % key tracking: +10.5 semitones, 11 into the root and −50 cents left.
        const auto [g, z] = zoneAt (inst, 64);
        CHECK (z->rootKey == 64 - 11);
        CHECK (z->fineTune == Approx (-50.0f).margin (1.0e-4));
        CHECK (slotsOf (inst, *g).empty());
    }
    {
        // pitch_keytrack=0 transpose=-12: a constant slot on the group.
        const auto [g, z] = zoneAt (inst, 65);
        CHECK (juce::exactlyEqual (z->pitchTracking, 0.0f));
        CHECK (z->rootKey == 65);
        const auto* slot = slotFor (inst, *g, ModTarget::pitch, ModSource::constant);
        REQUIRE (slot != nullptr);
        CHECK (juce::exactlyEqual (slot->amount, -12.0f));
    }
    {
        const auto [g, z] = zoneAt (inst, 68);
        CHECK (z->keyHi == 72);
        CHECK (z->keyFadeIn == 1);
        CHECK (z->keyFadeOut == 1);
        CHECK (g->crossfadeCurve == CrossfadeCurve::equalPower);
    }
    {
        const auto zones = zonesAt (inst, 66);
        REQUIRE (zones.size() == 2);
        CHECK (zones[0].group->crossfadeCurve == CrossfadeCurve::linearGain);
        CHECK (zones[0].zone->velLo == 1);
        CHECK (zones[0].zone->velHi == 79);
        CHECK (zones[0].zone->velFadeOut == 19);
        CHECK (zones[1].zone->velLo == 61);
        CHECK (zones[1].zone->velHi == 127);
        CHECK (zones[1].zone->velFadeIn == 19);
    }
    {
        const auto zones = zonesAt (inst, 74);
        REQUIRE (zones.size() == 3);
        for (int i = 0; i < 3; ++i)
        {
            CHECK (zones[(size_t) i].zone->rrLength == 3);
            CHECK (zones[(size_t) i].zone->rrPosition == i + 1);
        }
        const auto random = zonesAt (inst, 75);
        REQUIRE (random.size() == 2);
        CHECK (juce::exactlyEqual (random[0].zone->randomHi, 0.5f));
        CHECK (juce::exactlyEqual (random[1].zone->randomLo, 0.5f));
    }
    {
        const auto [g, z] = zoneAt (inst, 93);
        CHECK (z->offsets.envTime[0][1] == Approx (0.19f));
        CHECK (z->offsets.envSustain[0] == Approx (-0.3f));
    }
    {
        const auto [g, z] = zoneAt (inst, 96);
        CHECK (z->offsets.cutoff[0] == Approx (-24.0f));
        CHECK (z->offsets.resonance[0] == Approx (0.1f).margin (1.0e-4));
        const auto [g2, unfiltered] = zoneAt (inst, 98);
        CHECK (juce::exactlyEqual (unfiltered->offsets.cutoff[0], 120.0f));
    }
    {
        CHECK (zoneAt (inst, 103).zone->pan == Approx (-0.5f));
        const auto [g, keyed] = zoneAt (inst, 106);
        CHECK (keyed->keyScaleDbPerOct == Approx (6.0f));
        CHECK (keyed->levelDb == Approx (3.0f));
        CHECK (zoneAt (inst, 107).zone->oneShot);
        CHECK (zoneAt (inst, 108).zone->reverse);
        CHECK (zoneAt (inst, 109).zone->oneShot);
        CHECK (zoneAt (inst, 110).zone->start == 1200);
        CHECK (zonesAt (inst, 111).empty());
        CHECK (zonesAt (inst, 112).empty());
        CHECK (zonesAt (inst, 113).empty());
        CHECK (zoneAt (inst, 117).group->name == "Plain");
        CHECK (zoneAt (inst, 118).group->name == "Plain");
        const auto [gm, missing] = zoneAt (inst, 115);
        const auto* s = inst.findSample (missing->sampleId);
        REQUIRE (s != nullptr);
        CHECK (s->path == "samples/missing.wav");
        CHECK_FALSE (s->info.has_value());
    }
}

TEST_CASE ("SFZ feature file: group rules, choke and voices", "[sfz][import]")
{
    const auto read = importFeature();
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;

    {
        const auto zones = zonesAt (inst, 76);
        REQUIRE (zones.size() == 2);
        CHECK (zones[0].group->name == "Keys · Sustain");
        CHECK (zones[1].group->name == "Main · Staccato");
        REQUIRE (zones[0].group->rules.keySwitch.has_value());
        CHECK (zones[0].group->rules.keySwitch->lo == 24);
        CHECK (zones[0].group->rules.keySwitch->mode == KeySwitchMode::last);
        CHECK (zones[1].group->rules.keySwitch->lo == 25);
        CHECK (zoneAt (inst, 77).group->rules.keySwitch->mode == KeySwitchMode::down);
        CHECK (zoneAt (inst, 78).group->rules.keySwitch->mode == KeySwitchMode::up);
        CHECK (zoneAt (inst, 79).group->rules.keySwitch->mode == KeySwitchMode::previous);
        CHECK (zoneAt (inst, 79).group->rules.keySwitch->lo == 60);
    }
    {
        const auto& r = zoneAt (inst, 80).group->rules;
        REQUIRE (r.cc.size() == 1);
        CHECK (r.cc[0].cc == 64);
        CHECK (r.cc[0].lo == 64);
        CHECK (r.cc[0].hi == 127);
        REQUIRE (r.channel.has_value());
        CHECK (r.channel->lo == 2);
        CHECK (r.channel->hi == 3);
        REQUIRE (r.bend.has_value());
        CHECK (juce::exactlyEqual (r.bend->lo, -1.0f));
        CHECK (juce::exactlyEqual (r.bend->hi, 0.0f));
        REQUIRE (r.tempo.has_value());
        CHECK (juce::exactlyEqual (r.tempo->lo, 60.0f));
        CHECK (juce::exactlyEqual (r.tempo->hi, 140.0f));
    }
    {
        const auto& release = zoneAt (inst, 81).group->rules;
        CHECK (release.trigger == Trigger::release);
        CHECK_FALSE (release.releaseIgnoresSustain);
        CHECK (juce::exactlyEqual (release.releaseDecay, 6.0f));
        const auto& key = zoneAt (inst, 82).group->rules;
        CHECK (key.trigger == Trigger::release);
        CHECK (key.releaseIgnoresSustain);
        CHECK (juce::exactlyEqual (key.releaseDecay, 4.0f));
        CHECK (zoneAt (inst, 83).group->rules.trigger == Trigger::first);
        CHECK (zoneAt (inst, 84).group->rules.trigger == Trigger::legato);
    }
    {
        // off_by numbers in order of appearance: 2 → class 1, 3 → class 2.
        const auto& open = zoneAt (inst, 85).group->choke;
        const auto& closed = zoneAt (inst, 86).group->choke;
        const auto& mono = zoneAt (inst, 87).group->choke;
        CHECK (open.chokeClass == 0);
        CHECK (open.chokedBy == 1u);
        CHECK (open.fadeIsRelease);
        CHECK (closed.chokeClass == 1);
        CHECK (closed.chokedBy == 0u);
        CHECK (closed.fade == Approx (0.02f));
        CHECK (mono.chokeClass == 2);
        CHECK (mono.chokedBy == 2u);
        CHECK (mono.fade == Approx (0.006f));
        const auto [g, silence] = zoneAt (inst, 88);
        CHECK (silence->sampleId.isEmpty());
        CHECK (g->choke.chokeClass == 1);
        CHECK (zoneAt (inst, 89).zone->sampleId.isEmpty());
    }
    {
        const auto* g = zoneAt (inst, 90).group;
        CHECK (g->voiceLimit == 4);
        CHECK (g->notePolyphony == 2);
        CHECK_FALSE (g->noteSelfMask);
        CHECK (zoneAt (inst, 91).zone->output == 3);
        CHECK (zoneAt (inst, 92).zone->output == 0);
    }
    {
        const auto zones = zonesAt (inst, 114);
        REQUIRE (zones.size() == 2);
        const auto* g = zones[0].group;
        CHECK (g == zones[1].group);
        CHECK (g->crossfadeSource == CrossfadeSource::cc);
        CHECK (g->crossfadeNumber == 1);
        CHECK (g->crossfadeCurve == CrossfadeCurve::linearGain);
        CHECK (zones[0].zone->velLo == 1);
        CHECK (zones[0].zone->velFadeIn == 63);
        CHECK (zones[1].zone->velHi == 126);
        CHECK (zones[1].zone->velFadeOut == 62);
    }
}

TEST_CASE ("SFZ feature file: envelopes, LFOs and modulation", "[sfz][import]")
{
    const auto read = importFeature();
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;

    {
        const auto [g, z] = zoneAt (inst, 94);
        CHECK (z->offsets.envTime[1][1] == Approx (0.05f));
        CHECK (z->offsets.envTime[1][3] == Approx (0.3f));
        CHECK (z->offsets.envSustain[1] == Approx (0.2f));
        CHECK (z->offsets.envTime[1][4] == Approx (0.4f));
        CHECK (z->offsets.envTime[2][3] == Approx (0.1f));
        const auto* f = slotFor (inst, *g, ModTarget::filter1Cutoff, ModSource::env2);
        REQUIRE (f != nullptr);
        CHECK (f->via.source == ModSource::velocity);
        CHECK (f->amountAtViaMin == Approx (12.0f));
        CHECK (f->amount == Approx (18.0f));
        const auto* p = slotFor (inst, *g, ModTarget::pitch, ModSource::env3);
        REQUIRE (p != nullptr);
        CHECK (p->amount == Approx (-1.0f));
    }
    {
        const auto [g, z] = zoneAt (inst, 95);
        CHECK (inst.voice.lfo[1].rateHz == Approx (5.0f));
        CHECK (inst.voice.lfo[1].delay == Approx (0.2f));
        CHECK (inst.voice.lfo[1].fade == Approx (0.5f));
        CHECK (inst.voice.lfo[1].shape == LfoShape::triangle);
        CHECK (inst.voice.lfo[0].rateHz == Approx (2.0f));
        CHECK (inst.voice.lfo[2].rateHz == Approx (4.0f));
        const auto* vib = slotFor (inst, *g, ModTarget::pitch, ModSource::lfo2);
        REQUIRE (vib != nullptr);
        CHECK (vib->via.source == ModSource::cc);
        CHECK (vib->via.number == 1);
        CHECK (vib->amountAtViaMin == Approx (0.2f));
        CHECK (vib->amount == Approx (0.5f));
        const auto* wah = slotFor (inst, *g, ModTarget::filter1Cutoff, ModSource::lfo1);
        REQUIRE (wah != nullptr);
        CHECK (wah->amount == Approx (6.0f));
        const auto* trem = slotFor (inst, *g, ModTarget::volume, ModSource::lfo3);
        REQUIRE (trem != nullptr);
        CHECK (trem->amount == Approx (3.0f));
    }
    {
        const auto [g, z] = zoneAt (inst, 97);
        const auto* vel = slotFor (inst, *g, ModTarget::filter1Cutoff, ModSource::velocity);
        REQUIRE (vel != nullptr);
        CHECK (vel->amount == Approx (24.0f));
        const auto* sus = slotFor (inst, *g, envSustainTarget (0), ModSource::velocity);
        REQUIRE (sus != nullptr);
        CHECK (sus->amount == Approx (-0.2f));
        const auto* att = slotFor (inst, *g, envTimeTarget (0, 1), ModSource::velocity);
        REQUIRE (att != nullptr);
        CHECK (att->amount == Approx (std::log2 (0.11 / 0.01)).epsilon (1.0e-4));
    }
    {
        const auto [g, z] = zoneAt (inst, 105);
        const auto* start = slotFor (inst, *g, ModTarget::sampleStart, ModSource::random);
        REQUIRE (start != nullptr);
        CHECK (start->amount == Approx (500.0f / 12000.0f));
    }
    {
        const auto [g, z] = zoneAt (inst, 99);
        const auto mic = macroOf (inst, "Mic");
        const auto* amp = slotFor (inst, *g, ModTarget::level, ModSource::macro);
        REQUIRE (amp != nullptr);
        CHECK (amp->source.number == mic);
        CHECK (amp->source.invert);
        CHECK (juce::exactlyEqual (amp->amount, -1.0f));
        const auto* cut = slotFor (inst, *g, ModTarget::filter1Cutoff, ModSource::macro);
        REQUIRE (cut != nullptr);
        CHECK (cut->source.number == macroOf (inst, "Brightness"));
        CHECK (cut->amount == Approx (12.0f));
        const auto* vol = slotFor (inst, *g, ModTarget::volume, ModSource::macro);
        REQUIRE (vol != nullptr);
        CHECK (juce::exactlyEqual (vol->amount, -6.0f));
        CHECK (macroOf (inst, "CC 22") == vol->source.number);

        // pitch_oncc24=200 with curve 7 (0 at 0, 1 at 64 and above), tune_cc25=100 as an alias.
        int pitchSlots = 0;
        for (const auto* s : slotsOf (inst, *g))
            if (s->target == ModTarget::pitch)
            {
                ++pitchSlots;
                if (s->amount == Approx (2.0f))
                {
                    REQUIRE (s->source.points.size() == 3);
                    CHECK (juce::exactlyEqual (s->source.points[1].first, 64.0f));
                    CHECK (juce::exactlyEqual (s->source.points[1].second, 1.0f));
                }
                else
                {
                    CHECK (s->amount == Approx (1.0f));
                    CHECK (s->source.points.empty());
                }
            }
        CHECK (pitchSlots == 2);

        // CCs 26, 28 and 29 come after the eight macros and stay CCs.
        const auto* sus = slotFor (inst, *g, envSustainTarget (0), ModSource::cc);
        REQUIRE (sus != nullptr);
        CHECK (sus->source.number == 26);
        CHECK (sus->amount == Approx (-0.5f));
        const auto* off = slotFor (inst, *g, ModTarget::sampleStart, ModSource::cc);
        REQUIRE (off != nullptr);
        CHECK (off->amount == Approx (1000.0f / 12000.0f));
    }
}

TEST_CASE ("SFZ note_offset and octave_offset move every key-domain value", "[sfz][import]")
{
    const juce::File file = dataDir.getChildFile ("feature/virtual.sfz");
    SfzImportOptions options;
    options.fingerprints = false;
    options.sampleReader = [] (const juce::File&) { return std::nullopt; };
    const auto read = importSfzText ("<control> octave_offset=-1 note_offset=2\n"
                                     "<group> sw_last=36 sw_lokey=36 sw_hikey=37 <region> sample=a.wav lokey=60 hikey=62 pitch_keycenter=61\n"
                                     "<region> sample=b.wav key=c4 xfin_lokey=59 xfin_hikey=62\n",
                                     file, options);
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;
    REQUIRE (inst.groups.size() == 1);
    const auto& z = inst.groups[0].zones;
    REQUIRE (z.size() == 2);
    CHECK (z[0].keyLo == 50);
    CHECK (z[0].keyHi == 52);
    CHECK (z[0].rootKey == 51);
    CHECK (inst.groups[0].rules.keySwitch->lo == 26);
    CHECK (inst.voice.keySwitch->lo == 26);
    CHECK (inst.voice.keySwitch->hi == 27);
    CHECK (z[1].keyLo == 50);
    CHECK (z[1].rootKey == 50);
    CHECK (z[1].keyFadeIn == 2);
}

TEST_CASE ("SFZ regions of one group that differ in a group setting split into Agate groups", "[sfz][import]")
{
    SfzImportOptions options;
    options.fingerprints = false;
    options.sampleReader = [] (const juce::File&) { return std::nullopt; };
    const auto read = importSfzText ("<group> group_label=Kit\n"
                                     "<region> sample=a.wav key=36\n"
                                     "<region> sample=b.wav key=38 trigger=release\n"
                                     "<region> sample=c.wav key=40\n",
                                     dataDir.getChildFile ("feature/virtual.sfz"), options);
    REQUIRE (read.instrument.groups.size() == 2);
    CHECK (read.instrument.groups[0].name == "Kit");
    CHECK (read.instrument.groups[0].zones.size() == 2);
    CHECK (read.instrument.groups[1].name == "Kit · 2");
    const auto* split = read.report.find ("split", "<group>");
    REQUIRE (split != nullptr);
    CHECK (split->count == 1);
}

//==============================================================================
namespace
{
    struct LibraryCase
    {
        const char* file;
        int groups, zones, samples;
    };

    /** Mapping tables of the committed CC0 libraries, samples missing (src/formats/NOTES.md, Test material). */
    DocumentRead importLibrary (const char* relative)
    {
        SfzImportOptions options;
        options.fingerprints = false;
        return importSfz (dataDir.getChildFile (relative), options);
    }

    int count (const LoadReport& r, const juce::String& code)
    {
        int n = 0;
        for (const auto& i : r.items)
            if (i.code == code)
                n += i.count;
        return n;
    }
}

TEST_CASE ("SFZ CC0 libraries import with their samples missing", "[sfz][import][corpus]")
{
    for (const auto* file : { "ganjo/ganjo.sfz", "cowsynth/cowsynth_baggy.sfz", "cowsynth/cowsynth_fancy_pad.sfz", "virtuosity_drums/Programs/01-basic-kit.sfz",
                              "virtuosity_drums/Programs/02-full-kit.sfz", "frankensnare/Programs/05-14x5maplebrush.sfz",
                              "frankensnare/Programs/13-20x6poplarbrush.sfz", "frankensnare/Programs/99-extras.sfz",
                              "frankensnare/Programs/30-zigguratlev2.sfz" })
    {
        INFO (file);
        const auto read = importLibrary (file);
        REQUIRE (read.result.wasOk());
        CHECK (read.report.zones > 0);
        CHECK (count (read.report, "missingInclude") == 0);
        CHECK (count (read.report, "includeCycle") == 0);
        CHECK (count (read.report, "syntaxError") == 0);
        for (const auto& g : read.instrument.groups)
            for (const auto& z : g.zones)
                CHECK ((z.sampleId.isNotEmpty() || g.choke.chokeClass != 0 || g.choke.chokedBy != 0));
    }
}

TEST_CASE ("SFZ templates: every region has an empty sample and is left out, with one report item", "[sfz][import][corpus]")
{
    for (const auto* file : { "sfztemplates/basic_tutorial_template.sfz", "sfztemplates/audiojunkie_template.sfz" })
    {
        INFO (file);
        const auto read = importLibrary (file);
        REQUIRE (read.result.wasOk());
        CHECK (read.report.zones == 0);
        CHECK (count (read.report, "syntaxError") == 0);
        const auto* dropped = read.report.find ("dropped", "sample");
        REQUIRE (dropped != nullptr);
        CHECK (dropped->count > 0);
    }
}

TEST_CASE ("SFZ ganjo: backslash paths with spaces, round robins, the mapping table", "[sfz][import][corpus]")
{
    const auto read = importLibrary ("ganjo/ganjo.sfz");
    REQUIRE (read.result.wasOk());
    const auto& inst = read.instrument;

    // Hand-read from ganjo.sfz: every sample sits under Common/ or a per-string folder, `\` written.
    for (const auto& s : inst.samples)
    {
        CHECK_FALSE (s.path.containsChar ('\\'));
        CHECK (s.absolutePath.startsWith (dataDir.getChildFile ("ganjo").getFullPathName()));
    }
    bool spaced = false;
    for (const auto& s : inst.samples)
        spaced = spaced || s.path.containsChar (' ');
    CHECK (spaced);

    int roundRobin = 0;
    for (const auto& g : inst.groups)
        for (const auto& z : g.zones)
            roundRobin += z.rrLength > 0 ? 1 : 0;
    CHECK (roundRobin > 0);
}
