#include "build/BuildKit.h"
#include "support/ClaimedLength.h"
#include "support/ProcessorHelpers.h"
#include "support/ProcessorRig.h"
#include "support/ScratchFolder.h"

#include "dsp/analysis/AudioFile.h"
#include "dsp/build/ClientPort.h"
#include "dsp/build/Drop.h"
#include "dsp/build/FlexRender.h"
#include "dsp/build/Quick.h"
#include "dsp/build/QuickSlicing.h"
#include "dsp/build/Samples.h"
#include "dsp/build/ZoneAnalysis.h"
#include "formats/Pack.h"
#include "formats/PackZip.h"
#include "formats/SampleFiles.h"
#include "formats/SoundFont.h"
#include "dsp/stream/FrameReader.h"
#include "plugin/InstrumentBuilder.h"
#include "ui/views/quick/QuickPeaks.h"
#include "ui/views/wave/WavePeaks.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>

// The drop targets and the Quick slicing on the committed corpus with the real analysis, and the
// processor's record path (src/dsp/build/NOTES.md, Tests).

using namespace agate;
using namespace agate::build;
using Set = juce::AudioChannelSet;

namespace
{
    struct Real
    {
        Real() : rig (port, target) {}

        std::shared_ptr<Operation> run (std::shared_ptr<Operation> op)
        {
            REQUIRE (build::testing::pump (rig.mailbox, [this] { return port.deliver(); }, *op, 120.0));
            for (const auto& n : op->notes())
                UNSCOPED_INFO ("note: " << n);
            return op;
        }

        std::vector<juce::File> files (std::initializer_list<const char*> names)
        {
            std::vector<juce::File> out;
            for (const auto* n : names)
                out.push_back (build::testing::corpusFile (n));
            return out;
        }

        const engine::Group& lastGroup() const { return target.instrument.groups.back(); }

        ClientPort port { sharedAnalysisService() };
        build::testing::ValueTarget target;
        build::testing::Rig rig;
    };

    const engine::Zone* zoneNamed (const engine::Group& g, const juce::String& name)
    {
        for (const auto& z : g.zones)
            if (z.name == name)
                return &z;
        return nullptr;
    }
} // namespace

TEST_CASE ("Drop, Chromatic: one key per file from the start key, in name order", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::chromatic;
    const auto op = real.run (startDrop (real.rig.context,
                                         real.files ({ "vsco-UR1_C3_f_RR2", "vsco-LLVln_ArcoVib_G4_f", "vsco-PSBassoon_A#1_v2_1" }), s));
    REQUIRE (op->status() == Operation::Status::done);
    REQUIRE (real.target.edits.size() == 1);

    // The empty instrument's group is filled; no analysis ran.
    REQUIRE (real.target.instrument.groups.size() == 1);
    const auto& g = real.lastGroup();
    REQUIRE (g.zones.size() == 3);
    const auto* bassoon = zoneNamed (g, "vsco-PSBassoon_A#1_v2_1");
    const auto* violin = zoneNamed (g, "vsco-LLVln_ArcoVib_G4_f");
    const auto* upright = zoneNamed (g, "vsco-UR1_C3_f_RR2");
    REQUIRE ((bassoon != nullptr && violin != nullptr && upright != nullptr));
    CHECK (violin->keyLo == 36);
    CHECK (bassoon->keyLo == 37);
    CHECK (upright->keyLo == 38);
    CHECK (upright->keyHi == 38);
    CHECK (upright->rootKey == 38);
    CHECK (real.target.instrument.samples.size() == 3);

    // A second drop lands in a new group.
    real.run (startDrop (real.rig.context, real.files ({ "vsco-UR1_C3_f_RR2" }), s));
    CHECK (real.target.instrument.groups.size() == 2);
    CHECK (real.target.instrument.samples.size() == 3);
}

TEST_CASE ("Drop, Velocity stack: one key, layers by loudness", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::velocityStack;
    s.key = 50;
    const auto op = real.run (startDrop (real.rig.context,
                                         real.files ({ "nsynth-guitar_acoustic_010-024-127", "nsynth-guitar_acoustic_010-024-025",
                                                       "nsynth-guitar_acoustic_010-024-075" }), s));
    REQUIRE (op->status() == Operation::Status::done);

    const auto& g = real.lastGroup();
    REQUIRE (g.zones.size() == 3);
    const auto* soft = zoneNamed (g, "nsynth-guitar_acoustic_010-024-025");
    const auto* mid = zoneNamed (g, "nsynth-guitar_acoustic_010-024-075");
    const auto* loud = zoneNamed (g, "nsynth-guitar_acoustic_010-024-127");
    REQUIRE ((soft != nullptr && mid != nullptr && loud != nullptr));
    for (const auto* z : { soft, mid, loud })
    {
        CHECK (z->keyLo == 50);
        CHECK (z->keyHi == 50);
    }
    CHECK (soft->velLo == 1);
    CHECK (soft->velHi < mid->velLo);
    CHECK (mid->velHi < loud->velLo);
    CHECK (loud->velHi == 127);
}

TEST_CASE ("Drop, Optimized: roots, layers, loops for what sustains, crop", "[build][drop]")
{
    // The analysis decides the roots: VSCO's names disagree on middle C between instruments.
    Real real;
    real.rig.context.options.rootOrder = { analysis::RootSource::analysis, analysis::RootSource::header, analysis::RootSource::name };
    DropSettings s;
    s.target = DropTarget::optimized;
    const auto op = real.run (startDrop (real.rig.context,
                                         real.files ({ "vsco-LLVln_ArcoVib_G4_f", "vsco-UR1_C3_f_RR2", "vsco-Sum_SHTrumpet_sus_C3_v1_rr1",
                                                       "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", "egmd-11_rock_100_beat_4-4_56-dea9cc" }), s));
    REQUIRE (op->status() == Operation::Status::done);

    const auto& g = real.lastGroup();
    REQUIRE (g.zones.size() == 5);
    const auto* violin = zoneNamed (g, "vsco-LLVln_ArcoVib_G4_f");
    const auto* upright = zoneNamed (g, "vsco-UR1_C3_f_RR2");
    const auto* soft = zoneNamed (g, "vsco-Sum_SHTrumpet_sus_C3_v1_rr1");
    const auto* loud = zoneNamed (g, "vsco-Sum_SHTrumpet_sus_C3_v3_rr1");
    REQUIRE ((violin != nullptr && upright != nullptr && soft != nullptr && loud != nullptr));

    // The excerpts' pitches (corpus/excerpts.tsv); the trumpets share C3 as two layers.
    CHECK (violin->rootKey == 67);
    CHECK (upright->rootKey == 48);
    CHECK (soft->rootKey == 60);
    CHECK (loud->rootKey == 60);
    CHECK (soft->keyLo == loud->keyLo);
    CHECK (soft->velHi < loud->velLo);

    // Key ranges cover the keyboard without overlap between roots.
    std::set<int> covered;
    for (const auto& z : g.zones)
        if (z.velLo == 1)
            for (int k = z.keyLo; k <= z.keyHi; ++k)
                CHECK (covered.insert (k).second);

    // The sustained violin loops; the decaying upright does not.
    CHECK (violin->loop.mode != engine::LoopMode::off);
    CHECK (upright->loop.mode == engine::LoopMode::off);
}

TEST_CASE ("Drop: the decay check tells sustained notes from decaying ones", "[build][drop]")
{
    Real real;
    for (const auto* name : { "vsco-LLVln_ArcoVib_G4_f", "vsco-ViolaEns_susvib_B2_v2_1", "vsco-PSBassoon_A#1_v2_1",
                              "vsco-Sum_SHTrumpet_sus_C3_v1_rr1", "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", "vsco-UR1_C3_f_RR2",
                              "nsynth-guitar_acoustic_010-024-075", "nsynth-keyboard_acoustic_004-026-100" })
    {
        const auto file = build::testing::corpusFile (name);
        analysis::FileInfo info;
        juce::String why;
        const auto audio = analysis::readAudio (file, 0, -1, info, why);
        REQUIRE (audio.has_value());

        analysis::JobRequest request;
        request.sample = requestSample (probeFile (file));
        request.kinds = analysis::pitch;
        std::optional<analysis::JobResult> result;
        real.port.submit (request, [&] (const analysis::JobResult& r) { result = r; });
        for (int i = 0; i < 60000 && ! result.has_value(); ++i)
        {
            real.port.deliver();
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        REQUIRE (result.has_value());
        REQUIRE (result->pitch.has_value());

        const auto decay = decayDb (levelEnvelope (*audio), result->pitch->stableStart, result->pitch->stableEnd, result->rate);
        const auto decaying = juce::String (name).contains ("UR1") || juce::String (name).contains ("guitar")
                           || juce::String (name).contains ("keyboard");
        INFO (name << ": " << decay << " dB over " << result->pitch->stableSeconds << " s");
        CHECK ((decay > maxSustainDecayDb) == decaying);
    }
}

TEST_CASE ("Drop, Slice: one slice per key at the transients, Follow tempo ready", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::slice;
    const auto op = real.run (startDrop (real.rig.context, real.files ({ "egmd-11_rock_100_beat_4-4_56-dea9cc", "vsco-UR1_C3_f_RR2" }), s));
    REQUIRE (op->status() == Operation::Status::done);
    CHECK (op->notes().joinIntoString (" ").contains ("one file"));

    const auto view = quickView (real.target.instrument);
    REQUIRE (view.has_value());
    CHECK (view->mode == engine::QuickMode::slice);
    REQUIRE (view->slices.size() >= 4);
    const auto& zones = real.lastGroup().zones;
    CHECK (zones[view->slices[0]].keyLo == 36);
    CHECK (zones[view->slices[1]].keyLo == 37);
    CHECK (zones[view->slices[0]].start == 0);
    REQUIRE (zones[view->slices[0]].flex.has_value());
    CHECK_FALSE (zones[view->slices[0]].flex->enabled);
    CHECK (zones[view->slices[0]].flex->mode == engine::FlexMode::followTempo);
    CHECK (juce::exactlyEqual (zones[view->slices[0]].flex->tempo, 80.0));        // 6 s is two bars at 80
    UNSCOPED_INFO ("slices " << view->slices.size());
}

TEST_CASE ("Drop, Zone per note: a zone per note found", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::zonePerNote;
    s.key = 40;
    const auto op = real.run (startDrop (real.rig.context, real.files ({ "egmd-117_rock_95_beat_4-4_8-36a6e8" }), s));
    REQUIRE (op->status() == Operation::Status::done);

    const auto& g = real.lastGroup();
    REQUIRE (g.zones.size() >= 2);
    const auto frames = real.target.instrument.samples.front().info->frames;
    for (const auto& z : g.zones)
    {
        CHECK (z.start >= 0);
        CHECK (z.end <= frames);
        CHECK (z.start < z.end);
        CHECK (z.rrLength <= engine::maxRoundRobinLength);
    }
}

TEST_CASE ("Drop: files that are not audio are skipped, none left fails", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::chromatic;
    const auto op = real.run (startDrop (real.rig.context, { juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus/excerpts.tsv") }, s));
    CHECK (op->status() == Operation::Status::failed);
    CHECK (real.target.edits.empty());
}

TEST_CASE ("Drop: cancel stops the jobs and commits nothing", "[build][drop]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::optimized;
    auto op = startDrop (real.rig.context, real.files ({ "vsco-LLVln_ArcoVib_G4_f", "vsco-UR1_C3_f_RR2" }), s);
    op->cancel();
    CHECK (op->status() == Operation::Status::cancelled);
    CHECK (juce::exactlyEqual (op->progress(), 1.0f));
    real.rig.io.removeAllJobs (false, 10000);
    real.rig.mailbox.deliver();
    real.port.deliver();
    CHECK (real.target.edits.empty());
}

TEST_CASE ("Quick: Slice from Classic slices the sound, and re-slicing by equal parts keeps Flex", "[build][quick]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::chromatic;
    s.key = 60;
    real.run (startDrop (real.rig.context, real.files ({ "egmd-1_funk-groove1_138_beat_4-4_53-eda000" }), s));
    REQUIRE (quickView (real.target.instrument)->mode == engine::QuickMode::classic);

    const auto sliced = real.run (startModeSwitch (real.rig.context, engine::QuickMode::slice, 100.0));
    REQUIRE (sliced->status() == Operation::Status::done);
    auto view = quickView (real.target.instrument);
    REQUIRE (view->mode == engine::QuickMode::slice);
    REQUIRE (view->slices.size() >= 4);
    // The name has no "bpm" token: 6 s is two bars at 80.
    CHECK (juce::exactlyEqual (real.target.instrument.groups.front().zones[view->slices.front()].flex->tempo, 80.0));

    engine::QuickSettings::Slice equal;
    equal.method = engine::SliceMethod::equal;
    equal.divisions = 8;
    real.run (startSlicing (real.rig.context, equal, 100.0));
    view = quickView (real.target.instrument);
    CHECK (view->slices.size() == 8);

    // Classic comes back with the zone the drop made.
    real.run (startModeSwitch (real.rig.context, engine::QuickMode::classic, 100.0));
    CHECK (quickView (real.target.instrument)->mode == engine::QuickMode::classic);
    CHECK (real.target.instrument.groups.front().zones.front().rootKey == 60);
}

TEST_CASE ("Zone analysis: root key, auto-loop's next candidate, crop and normalise on existing zones", "[build][zones]")
{
    Real real;
    DropSettings s;
    s.target = DropTarget::chromatic;
    real.run (startDrop (real.rig.context,
                         real.files ({ "vsco-PSBassoon_A#1_v2_1", "vsco-LLVln_ArcoVib_G4_f", "nsynth-guitar_acoustic_010-024-025",
                                       "nsynth-guitar_acoustic_010-024-127" }), s));
    const auto idOf = [&] (const char* name)
    {
        const auto* z = zoneNamed (real.lastGroup(), name);
        REQUIRE (z != nullptr);
        return z->id;
    };
    const auto zoneOf = [&] (const juce::String& id) -> const engine::Zone&
    {
        for (const auto& z : real.lastGroup().zones)
            if (z.id == id)
                return z;
        FAIL ("zone " << id << " is gone");
        return real.lastGroup().zones.front();
    };
    const auto bassoon = idOf ("vsco-PSBassoon_A#1_v2_1");
    const auto violin = idOf ("vsco-LLVln_ArcoVib_G4_f");
    const auto soft = idOf ("nsynth-guitar_acoustic_010-024-025");
    const auto loud = idOf ("nsynth-guitar_acoustic_010-024-127");
    const auto edits = real.target.edits.size();

    SECTION ("Find root key: the analysis first, one undo step")
    {
        real.rig.context.options.rootOrder = { analysis::RootSource::analysis, analysis::RootSource::header, analysis::RootSource::name };
        const auto op = real.run (startZoneAnalysis (real.rig.context, { bassoon, violin }, ZoneJob::rootKey));
        REQUIRE (op->status() == Operation::Status::done);
        CHECK (real.target.edits.size() == edits + 1);
        // The pitch job's roots for these excerpts (analysis/PitchTests.cpp), not the names'.
        CHECK (zoneOf (bassoon).rootKey == 46);
        CHECK (zoneOf (violin).rootKey == 67);
        CHECK (zoneOf (bassoon).keyLo == 39);       // the ranges are not the job's: Chromatic's, in name order
    }

    SECTION ("Auto-loop: each repeat takes the next candidate; a loop the user set restarts the list")
    {
        const auto first = real.run (startZoneAnalysis (real.rig.context, { violin }, ZoneJob::autoLoop));
        REQUIRE (first->status() == Operation::Status::done);
        const auto loop0 = zoneOf (violin).loop;
        CHECK (loop0.mode == engine::LoopMode::forward);
        CHECK (loop0.crossfadeShape == engine::LoopCrossfadeShape::correlated);

        real.run (startZoneAnalysis (real.rig.context, { violin }, ZoneJob::autoLoop));
        const auto loop1 = zoneOf (violin).loop;
        CHECK (loop1.mode == engine::LoopMode::forward);
        CHECK_FALSE (loop1 == loop0);

        // A hand-set loop is not a candidate: the next press starts from the first again.
        auto i = real.target.instrument;
        for (auto& z : i.groups.back().zones)
            if (z.id == violin)
                z.loop.start += 1;
        real.target.instrument = i;
        real.run (startZoneAnalysis (real.rig.context, { violin }, ZoneJob::autoLoop));
        CHECK (zoneOf (violin).loop == loop0);

        // Play to end on release is the user's: a press keeps it.
        i = real.target.instrument;
        for (auto& z : i.groups.back().zones)
            if (z.id == violin)
                z.loop.playToEndOnRelease = true;
        real.target.instrument = i;
        real.run (startZoneAnalysis (real.rig.context, { violin }, ZoneJob::autoLoop));
        CHECK (zoneOf (violin).loop.playToEndOnRelease);
        CHECK_FALSE (zoneOf (violin).loop == loop0);
    }

    SECTION ("A group the user edits while the job runs is left as the user set it")
    {
        const auto op = startZoneAnalysis (real.rig.context, { violin }, ZoneJob::autoLoop);
        auto i = real.target.instrument;
        engine::LoopSettings mine;
        mine.mode = engine::LoopMode::alternate;
        mine.start = 1000;
        mine.end = 20000;
        for (auto& z : i.groups.back().zones)
            if (z.id == violin)
                z.loop = mine;
        real.target.instrument = i;
        real.run (op);
        CHECK (op->status() == Operation::Status::done);
        CHECK (zoneOf (violin).loop == mine);
        CHECK (op->notes().joinIntoString (" ").contains ("left as you set them"));
        CHECK (real.target.edits.size() == edits);  // nothing changed: no empty undo step
    }

    SECTION ("Crop: the audible part with 1 ms fades")
    {
        const auto op = real.run (startZoneAnalysis (real.rig.context, { soft, loud }, ZoneJob::crop));
        REQUIRE (op->status() == Operation::Status::done);
        for (const auto& id : { soft, loud })
        {
            const auto& z = zoneOf (id);
            CHECK (z.fadeIn == 16);                 // 1 ms at 16 kHz
            CHECK (z.fadeOut == 16);
            CHECK (z.end > z.start);
        }
    }

    SECTION ("Normalise: each zone to the target, or one gain per stack")
    {
        const auto each = real.run (startZoneAnalysis (real.rig.context, { soft, loud }, ZoneJob::normalise));
        REQUIRE (each->status() == Operation::Status::done);
        // NSynth's notes are peak-normalised, so the layers' loudness differs by their timbre only.
        const auto softEach = zoneOf (soft).levelDb, loudEach = zoneOf (loud).levelDb;
        CHECK (std::abs (softEach - loudEach) > 0.5f);

        // The two guitar notes on one key range: one gain, the loud one's.
        auto i = real.target.instrument;
        for (auto& z : i.groups.back().zones)
            if (z.id == soft || z.id == loud)
            {
                z.keyLo = 24;
                z.keyHi = 24;
                z.levelDb = 0.0f;
            }
        real.target.instrument = i;
        ZoneJobSettings balance;
        balance.keepStackBalance = true;
        real.run (startZoneAnalysis (real.rig.context, { soft, loud }, ZoneJob::normalise, balance));
        CHECK (juce::exactlyEqual (zoneOf (soft).levelDb, zoneOf (loud).levelDb));
        CHECK (juce::exactlyEqual (zoneOf (loud).levelDb, std::min (softEach, loudEach)));
    }
}

TEST_CASE ("Crop to new file: the zone's region with its fades, the source untouched", "[build][zones]")
{
    Real real;
    const juce::TemporaryFile folder;
    REQUIRE (folder.getFile().createDirectory().wasOk());
    real.target.document = folder.getFile().getChildFile ("Strings.agate");

    DropSettings s;
    s.target = DropTarget::chromatic;
    real.run (startDrop (real.rig.context, real.files ({ "vsco-LLVln_ArcoVib_G4_f" }), s));
    auto i = real.target.instrument;
    auto& zone = i.groups.back().zones.front();
    zone.start = 4410;
    zone.end = 4410 + 88200;
    zone.fadeIn = 441;
    zone.fadeOut = 882;
    zone.loop.mode = engine::LoopMode::forward;
    zone.loop.start = 44100;
    zone.loop.end = 66150;
    real.target.instrument = i;
    const auto id = zone.id;
    const auto source = build::testing::corpusFile ("vsco-LLVln_ArcoVib_G4_f");
    juce::MemoryBlock before;
    REQUIRE (source.loadFileAsData (before));

    const auto op = real.run (startCropToFile (real.rig.context, id));
    REQUIRE (op->status() == Operation::Status::done);
    const auto& cropped = real.target.instrument.groups.back().zones.front();
    CHECK (cropped.start == 0);
    CHECK (cropped.end == engine::endOfSample);
    CHECK (cropped.fadeIn == 0);
    CHECK (cropped.fadeOut == 0);
    CHECK (cropped.loop.start == 44100 - 4410);
    CHECK (cropped.loop.end == 66150 - 4410);
    const auto* sample = real.target.instrument.findSample (cropped.sampleId);
    REQUIRE (sample != nullptr);
    CHECK (sample->info->frames == 88200);
    CHECK (juce::File (sample->absolutePath) == croppedFileFor (real.target.document, zone));
    CHECK (real.target.instrument.samples.size() == 1);     // the source is no longer used
    juce::MemoryBlock after;
    REQUIRE (source.loadFileAsData (after));
    CHECK (after == before);
}

TEST_CASE ("Render Flex: the zone stretched into a file beside the instrument, and live again", "[build][flex]")
{
    Real real;
    const juce::TemporaryFile folder;
    REQUIRE (folder.getFile().createDirectory().wasOk());
    real.target.document = folder.getFile().getChildFile ("Kit.agate");

    DropSettings s;
    s.target = DropTarget::chromatic;
    real.run (startDrop (real.rig.context, real.files ({ "egmd-11_rock_100_beat_4-4_56-dea9cc" }), s));
    auto i = real.target.instrument;
    auto& zone = i.groups.back().zones.front();
    engine::FlexSettings flex;
    flex.enabled = true;
    flex.mode = engine::FlexMode::followTempo;
    flex.tempo = 100.0;
    zone.flex = flex;
    real.target.instrument = i;
    const auto id = zone.id;
    const auto original = real.target.instrument.samples.size();

    // Follow tempo at 120 BPM over the zone's 100: Speed 1.2.
    const auto* sample = real.target.instrument.findSample (zone.sampleId);
    REQUIRE (sample != nullptr);
    const auto info = *sample->info;     // the render replaces the instrument, and the sample with it
    CHECK (renderSpeed (zone, info.rate, info.frames, 120.0) == Catch::Approx (1.2));
    CHECK (renderSpeed (zone, info.rate, info.frames, std::nullopt) == Catch::Approx (1.0));

    const auto op = real.run (startRenderFlex (real.rig.context, id, 120.0));
    REQUIRE (op->status() == Operation::Status::done);
    const auto file = renderedFlexFile (real.target.document, id);
    CHECK (file == folder.getFile().getChildFile ("Kit Flex").getChildFile (id + ".wav"));
    REQUIRE (file.existsAsFile());

    const auto& rendered = real.target.instrument.groups.back().zones.front();
    REQUIRE (rendered.flex.has_value());
    const auto* renderedSample = real.target.instrument.findSample (rendered.flex->renderedSampleId);
    REQUIRE (renderedSample != nullptr);
    CHECK (real.target.instrument.samples.size() == original + 1);
    // 1.2 times as fast: about 1 / 1.2 of the frames, plus the stretcher's tail.
    const auto ratio = (double) renderedSample->info->frames / (double) info.frames;
    CHECK (ratio > 1.0 / 1.2);
    CHECK (ratio < 1.0 / 1.2 + 0.05);

    // A zone whose Flex changes while it renders gets no stale file.
    const auto stale = startRenderFlex (real.rig.context, id, 120.0);
    auto changed = real.target.instrument;
    changed.groups.back().zones.front().flex->speed = 2.0f;
    real.target.instrument = changed;
    real.run (stale);
    CHECK (stale->status() == Operation::Status::failed);

    const auto live = liveFlex (real.rig.context, id);
    CHECK (live->status() == Operation::Status::done);
    CHECK (real.target.instrument.groups.back().zones.front().flex->renderedSampleId.isEmpty());
    CHECK (real.target.instrument.samples.size() == original);

    CHECK (startRenderFlex (real.rig.context, "z00000000", 120.0)->status() == Operation::Status::failed);
}

TEST_CASE ("Processor: the Record input reaches the recorder before the engine writes", "[build][record][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    REQUIRE (p.setBusesLayout (agate::testing::layout (Set::stereo(), Set::stereo(), 0u)));
    CHECK (p.isRecordInputOn());
    p.prepareToPlay (48000.0, 512);

    REQUIRE (p.getRecorder().arm (1.0f, false, -40.0f));
    const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    auto buffer = agate::testing::noise (channels, 512, 3u);
    const auto left = p.getChannelIndexInProcessBlockBuffer (true, 0, 0);
    const auto expected = buffer.getSample (left, 100);
    juce::MidiBuffer midi;
    p.processBlock (buffer, midi);

    CHECK (p.getRecorder().framesRecorded() == 512);
    p.getRecorder().stop();
    const auto take = p.getRecorder().takeFinished();
    REQUIRE (take.has_value());
    CHECK (juce::exactlyEqual (take->left[100], expected));

    // A new rate ends a take.
    REQUIRE (p.getRecorder().arm (1.0f, false, -40.0f));
    p.processBlock (buffer, midi);
    p.prepareToPlay (44100.0, 512);
    CHECK (p.getRecorder().end() == RecordBuffer::End::rateChanged);
    p.getRecorder().cancel();

    AgateProcessor off;
    CHECK_FALSE (off.isRecordInputOn());
}

TEST_CASE ("Builder: edits are undo steps on the processor's instrument", "[build][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    auto& builder = p.getBuilder();

    auto instrument = p.getInstrumentData();
    instrument.ui.view = engine::UiView::quick;
    p.setInstrumentData (instrument, {});

    const auto op = builder.openAsInstrument();
    CHECK (op->status() == Operation::Status::done);
    CHECK (p.getInstrumentData().ui.view == engine::UiView::map);
    REQUIRE (builder.undoManager().canUndo());
    builder.undoManager().undo();
    CHECK (p.getInstrumentData().ui.view == engine::UiView::quick);

    // Without a Record input, Record fails at once.
    CHECK (builder.record()->status() == Operation::Status::failed);
    CHECK (builder.dragMidi() == juce::File());
}

TEST_CASE ("Zone analysis: Crop keeps slices within their own regions; Find root key keeps a root no source gives", "[build][zones]")
{
    Real real;
    juce::Random random (3);
    auto i = engine::newInstrument (random);
    const auto probe = probeFile (build::testing::corpusFile ("egmd-11_rock_100_beat_4-4_56-dea9cc"));
    REQUIRE (probe.ok);
    engine::Zone z;
    z.id = "z00000001";
    z.sampleId = addSample (i, probe, {}, random);
    i.groups.front().zones.push_back (z);
    engine::assignHandles (i);
    const auto frames = probe.info.frames;
    i = applySlices (i, { 0, frames / 4, frames / 2, 3 * frames / 4 }, frames, probe.info.rate, {}, std::nullopt, random);
    for (auto& s : i.groups.front().zones)
        s.rootKey = 36;
    real.target.instrument = i;

    std::vector<juce::String> ids;
    for (const auto& s : i.groups.front().zones)
        ids.push_back (s.id);

    real.run (startZoneAnalysis (real.rig.context, ids, ZoneJob::crop));
    const auto& zones = real.target.instrument.groups.front().zones;
    REQUIRE (zones.size() == 4);
    for (size_t k = 0; k < zones.size(); ++k)
    {
        const auto& before = i.groups.front().zones[k];
        INFO ("slice " << k);
        CHECK (zones[k].start >= before.start);
        CHECK (zones[k].end <= (before.end == engine::endOfSample ? frames : before.end));
        CHECK (zones[k].slice == before.slice);
    }

    // Drums: no header, no name key, no confident pitch. The hand-set root stays.
    const auto op = real.run (startZoneAnalysis (real.rig.context, { ids.front() }, ZoneJob::rootKey));
    CHECK (op->status() == Operation::Status::done);
    CHECK (real.target.instrument.groups.front().zones.front().rootKey == 36);
}

TEST_CASE ("Zone analysis: a second Auto-loop on the same zone waits and takes the next candidate", "[build][zones]")
{
    Real real;
    juce::Random random (3);
    auto i = engine::newInstrument (random);
    const auto probe = probeFile (build::testing::corpusFile ("vsco-PSBassoon_A#1_v2_1"));
    REQUIRE (probe.ok);
    engine::Zone z;
    z.id = "z00000001";
    z.sampleId = addSample (i, probe, {}, random);
    i.groups.front().zones.push_back (z);
    engine::assignHandles (i);
    real.target.instrument = i;

    const auto first = startZoneAnalysis (real.rig.context, { z.id }, ZoneJob::autoLoop);
    const auto second = startZoneAnalysis (real.rig.context, { z.id }, ZoneJob::autoLoop, {}, first);
    real.run (first);
    const auto loopAfterFirst = real.target.instrument.groups.front().zones.front().loop;
    REQUIRE (loopAfterFirst.mode != engine::LoopMode::off);
    real.run (second);
    CHECK (second->status() == Operation::Status::done);
    CHECK (second->notes().isEmpty());
    CHECK (real.target.edits.size() == 2);
    CHECK_FALSE (real.target.instrument.groups.front().zones.front().loop == loopAfterFirst);
}

TEST_CASE ("Quick: slicing fails when the sound changed while it was measured", "[build][quick]")
{
    build::testing::ValueTarget target;
    build::testing::FakeAnalysis analysis;
    build::testing::Rig rig (analysis, target);
    analysis.answer = [] (const analysis::JobRequest&)
    {
        analysis::JobResult r;
        r.status = analysis::JobResult::Status::done;
        r.onsets = analysis::OnsetResult {};
        return r;
    };

    juce::Random random (5);
    auto classic = engine::newInstrument (random);
    const auto drums = probeFile (build::testing::corpusFile ("egmd-11_rock_100_beat_4-4_56-dea9cc"));
    REQUIRE (drums.ok);
    engine::Zone z;
    z.id = "z00000001";
    z.sampleId = addSample (classic, drums, {}, random);
    classic.groups.front().zones.push_back (z);
    engine::assignHandles (classic);
    target.instrument = classic;

    engine::QuickSettings::Slice equal;
    equal.method = engine::SliceMethod::equal;
    equal.divisions = 4;
    const auto op = startSlicing (rig.context, equal, 120.0);

    // A take lands in Classic before the onsets come back.
    const auto take = probeFile (build::testing::corpusFile ("vsco-UR1_C3_f_RR2"));
    REQUIRE (take.ok);
    auto replaced = target.instrument;
    replaced.groups.front().zones.front().sampleId = addSample (replaced, take, {}, random);
    dropUnusedSamples (replaced);
    target.instrument = replaced;

    REQUIRE (build::testing::pump (rig.mailbox, [&] { return analysis.deliver(); }, *op));
    CHECK (op->status() == Operation::Status::failed);
    CHECK (target.edits.empty());
}

namespace
{
    analysis::JobResult analysed (const engine::SampleRef& sample, std::uint32_t kinds = 31, std::int64_t start = 0, std::int64_t end = engine::endOfSample)
    {
        ClientPort port { sharedAnalysisService() };
        analysis::JobRequest request;
        request.sample = sample;
        request.kinds = kinds;
        request.start = start;
        request.end = end;
        std::optional<analysis::JobResult> out;
        port.submit (std::move (request), [&] (const analysis::JobResult& r) { out = r; });
        for (int i = 0; i < 60000 && ! out.has_value(); ++i)
        {
            port.deliver();
            juce::Thread::sleep (2);
        }
        REQUIRE (out.has_value());
        INFO (out->why);
        REQUIRE (out->status == analysis::JobResult::Status::done);
        return *out;
    }

    void checkSameResults (const analysis::JobResult& a, const analysis::JobResult& b)
    {
        CHECK (juce::exactlyEqual (a.rate, b.rate));
        CHECK (a.channels == b.channels);
        CHECK (a.frames == b.frames);

        REQUIRE ((a.pitch.has_value() && b.pitch.has_value()));
        CHECK (a.pitch->voiced == b.pitch->voiced);
        CHECK (juce::exactlyEqual (a.pitch->f0, b.pitch->f0));
        CHECK (a.pitch->rootKey == b.pitch->rootKey);
        CHECK (juce::exactlyEqual (a.pitch->fineTune, b.pitch->fineTune));
        CHECK (a.pitch->stableStart == b.pitch->stableStart);
        CHECK (a.pitch->stableEnd == b.pitch->stableEnd);

        REQUIRE ((a.loudness.has_value() && b.loudness.has_value()));
        CHECK (juce::exactlyEqual (a.loudness->integrated, b.loudness->integrated));
        CHECK (juce::exactlyEqual (a.loudness->peakDb, b.loudness->peakDb));
        CHECK (a.loudness->blockPowers == b.loudness->blockPowers);

        REQUIRE ((a.onsets.has_value() && b.onsets.has_value()));
        REQUIRE (a.onsets->peaks.size() == b.onsets->peaks.size());
        for (size_t i = 0; i < a.onsets->peaks.size(); ++i)
        {
            CHECK (a.onsets->peaks[i].frame == b.onsets->peaks[i].frame);
            CHECK (juce::exactlyEqual (a.onsets->peaks[i].height, b.onsets->peaks[i].height));
        }

        REQUIRE ((a.loop.has_value() && b.loop.has_value()));
        REQUIRE (a.loop->candidates.size() == b.loop->candidates.size());
        for (size_t i = 0; i < a.loop->candidates.size(); ++i)
        {
            CHECK (a.loop->candidates[i].start == b.loop->candidates[i].start);
            CHECK (a.loop->candidates[i].end == b.loop->candidates[i].end);
            CHECK (juce::exactlyEqual (a.loop->candidates[i].ncc, b.loop->candidates[i].ncc));
            CHECK (juce::exactlyEqual (a.loop->candidates[i].r, b.loop->candidates[i].r));
        }

        REQUIRE ((a.crop.has_value() && b.crop.has_value()));
        CHECK (a.crop->start == b.crop->start);
        CHECK (a.crop->end == b.crop->end);
    }

    /** Every frame of a reader as a 16-bit WAV whose samples decode to the same floats. */
    void writeExact16 (stream::FrameReader& reader, const juce::File& file)
    {
        const auto n = (int) reader.lengthInFrames;
        juce::AudioBuffer<float> audio (reader.numChannels, n);
        for (int done = 0; done < n;)
        {
            std::vector<float*> at;
            for (int c = 0; c < reader.numChannels; ++c)
                at.push_back (audio.getWritePointer (c, done));
            const auto got = (int) reader.read (at.data(), reader.numChannels, done, n - done);
            REQUIRE (got > 0);
            done += got;
        }
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (out.openedOk());
        const auto dataBytes = n * reader.numChannels * 2;
        const auto rate = juce::roundToInt (reader.sampleRate);
        out.write ("RIFF", 4);
        out.writeInt (36 + dataBytes);
        out.write ("WAVEfmt ", 8);
        out.writeInt (16);
        out.writeShort (1);
        out.writeShort ((short) reader.numChannels);
        out.writeInt (rate);
        out.writeInt (rate * reader.numChannels * 2);
        out.writeShort ((short) (reader.numChannels * 2));
        out.writeShort (16);
        out.write ("data", 4);
        out.writeInt (dataBytes);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < reader.numChannels; ++c)
                out.writeShort ((short) std::lround (audio.getSample (c, i) * 32768.0f));
    }

    /** Two corpus notes and a WAV with a smpl chunk, plain and packed, one zone each. */
    struct Packed
    {
        Packed()
        {
            const auto looped = folder.getFolder().getChildFile ("Looped.wav");
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> out = looped.createOutputStream();
            auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (24)
                                                        .withMetadataValues ({ { "MidiUnityNote", "57" }, { "MidiPitchFraction", "0" }, { "NumSampleLoops", "1" },
                                                                               { "Loop0Type", "0" }, { "Loop0Start", "1000" }, { "Loop0End", "1999" } }));
            REQUIRE (writer != nullptr);
            juce::AudioBuffer<float> tone (1, 44100);
            for (int i = 0; i < tone.getNumSamples(); ++i)
                tone.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / 44100.0));
            REQUIRE (writer->writeFromAudioSampleBuffer (tone, 0, tone.getNumSamples()));
            writer.reset();

            juce::Random rng (3);
            plain = engine::newInstrument (rng);
            plain.meta.name = "Packed";
            int n = 0;
            for (const auto& file : { build::testing::corpusFile ("vsco-PSBassoon_A#1_v2_1"), build::testing::corpusFile ("vsco-LLVln_ArcoVib_G4_f"), looped })
            {
                const auto probed = probeFile (file);
                REQUIRE (probed.ok);
                engine::Zone z;
                z.id = "z0000000" + juce::String (++n);
                z.sampleId = addSample (plain, probed, {}, rng);
                plain.groups[0].zones.push_back (z);
            }
            engine::assignHandles (plain);

            archive = folder.getFolder().getChildFile ("Notes.agatepack");
            REQUIRE (formats::pack::write ({ { plain, formats::locateSamples (plain, {}, {}) } }, archive).result.wasOk());
            auto read = formats::pack::readInstrument (archive, "Packed.agate");
            REQUIRE (read.result.wasOk());
            packed = std::move (read.instrument);
            REQUIRE (packed.samples.size() == 3);
            for (const auto& s : packed.samples)
                REQUIRE (s.container.type == engine::SampleContainer::Type::zip);
        }

        agate::testing::ScratchFolder folder { "agate-packed" };
        juce::File archive;
        engine::Instrument plain, packed;
    };
} // namespace

TEST_CASE ("Analysis: a sample in a pack gives what its plain file gives, each entry its own", "[build][containers]")
{
    const Packed kit;

    // All kinds, twice: the second run comes from the cache, which must not mix up the entries of one archive.
    for (int run = 0; run < 2; ++run)
        for (size_t i = 0; i < 3; ++i)
        {
            INFO ("run " << run << ", " << kit.packed.samples[i].container.entry);
            const auto plain = analysed (kit.plain.samples[i]);
            const auto packed = analysed (kit.packed.samples[i]);
            checkSameResults (packed, plain);
            CHECK (packed.header.unityNote == plain.header.unityNote);
            CHECK (packed.header.loop == plain.header.loop);
        }
    CHECK (analysed (kit.packed.samples[2]).header.unityNote == 57);
    CHECK (analysed (kit.packed.samples[0]).pitch->rootKey != analysed (kit.packed.samples[1]).pitch->rootKey);

    // A region too.
    checkSameResults (analysed (kit.packed.samples[1], 31, 4410, 88200), analysed (kit.plain.samples[1], 31, 4410, 88200));
}

TEST_CASE ("Analysis: a SoundFont's sample gives what the same audio in a file gives", "[build][containers]")
{
    const auto bank = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/fluidr3/FluidR3_GS.sf2");
    const auto read = formats::importSoundFont (bank, 0);
    REQUIRE (read.result.wasOk());
    REQUIRE (read.instrument.samples.size() > 1);
    const agate::testing::ScratchFolder folder { "agate-sf2-plain" };
    const auto file = folder.getFolder().getChildFile ("plain.wav");

    int compared = 0;
    for (const auto& sample : read.instrument.samples)
    {
        if (++compared > 3)
            break;
        INFO (sample.container.sampleName);
        REQUIRE (sample.container.type == engine::SampleContainer::Type::sf2);
        const auto reader = stream::makeFileReaderSource()->open ({ bank, sample.container, sample.fingerprint });
        REQUIRE (reader != nullptr);
        writeExact16 (*reader, file);
        checkSameResults (analysed (sample), analysed (requestSample (probeFile (file))));
        CHECK (audioName (sample, bank) == sample.container.sampleName);
    }
}

TEST_CASE ("Analysis: a missing pack, a missing entry and a cancel in a pack end with their reason", "[build][containers]")
{
    const Packed kit;
    ClientPort port { sharedAnalysisService() };
    const auto resultOf = [&] (const engine::SampleRef& sample, bool cancel)
    {
        analysis::JobRequest request;
        request.sample = sample;
        request.kinds = 31;
        std::optional<analysis::JobResult> out;
        const auto id = port.submit (std::move (request), [&] (const analysis::JobResult& r) { out = r; });
        if (cancel)
            port.cancel (id);
        for (int i = 0; i < 30000 && ! out.has_value(); ++i)
        {
            port.deliver();
            juce::Thread::sleep (1);
        }
        REQUIRE (out.has_value());
        return *out;
    };

    auto sample = kit.packed.samples[0];
    sample.fingerprint = {};
    const auto cancelled = resultOf (sample, true);
    CHECK (cancelled.status == analysis::JobResult::Status::cancelled);
    CHECK_FALSE (cancelled.pitch.has_value());

    auto gone = sample;
    gone.container.entry = "Samples/none.wav";
    CHECK (resultOf (gone, false).why == "the sample could not be read from Notes.agatepack");
    gone.absolutePath = kit.archive.getSiblingFile ("none.agatepack").getFullPathName();
    CHECK (resultOf (gone, false).why == "the file is missing");
}

TEST_CASE ("Zone analysis: every job on a pack's zones does what it does on plain files; writing a file is refused", "[build][zones][containers]")
{
    const Packed kit;
    const auto zonesAfter = [&] (const engine::Instrument& start)
    {
        Real real;
        real.target.instrument = start;
        std::vector<juce::String> ids;
        for (const auto& z : start.groups[0].zones)
            ids.push_back (z.id);
        for (const auto job : { ZoneJob::rootKey, ZoneJob::autoLoop, ZoneJob::crop, ZoneJob::normalise })
        {
            const auto op = real.run (startZoneAnalysis (real.rig.context, ids, job));
            CHECK (op->status() == Operation::Status::done);
            for (const auto& n : op->notes())
                CHECK_FALSE (n.contains ("agatepack"));
        }
        return real.target.instrument.groups[0].zones;
    };

    const auto plain = zonesAfter (kit.plain), packed = zonesAfter (kit.packed);
    REQUIRE (plain.size() == packed.size());
    for (size_t i = 0; i < plain.size(); ++i)
    {
        INFO (i);
        CHECK (packed[i].rootKey == plain[i].rootKey);
        CHECK (juce::exactlyEqual (packed[i].fineTune, plain[i].fineTune));
        CHECK (packed[i].loop == plain[i].loop);
        CHECK (packed[i].start == plain[i].start);
        CHECK (packed[i].end == plain[i].end);
        CHECK (juce::exactlyEqual (packed[i].levelDb, plain[i].levelDb));
    }
    CHECK (plain[0].rootKey == 46);

    Real real;
    real.target.instrument = kit.packed;
    const auto op = real.run (startCropToFile (real.rig.context, kit.packed.groups[0].zones[0].id));
    CHECK (op->status() == Operation::Status::failed);
    CHECK (op->error() == "This sample is inside Notes.agatepack: crop the zone to its audible part instead");
    CHECK (real.target.edits.empty());
}

TEST_CASE ("Crop to new file never writes over an existing file", "[build][zones]")
{
    Real real;
    const juce::TemporaryFile folder;
    REQUIRE (folder.getFile().createDirectory().wasOk());
    real.target.document = folder.getFile().getChildFile ("Strings.agate");

    DropSettings s;
    s.target = DropTarget::chromatic;
    real.run (startDrop (real.rig.context, real.files ({ "vsco-LLVln_ArcoVib_G4_f" }), s));
    const auto zone = real.target.instrument.groups.back().zones.front();

    // Another instance of the same document cropped the same zone already.
    const auto taken = croppedFileFor (real.target.document, zone);
    REQUIRE (taken.getParentDirectory().createDirectory().wasOk());
    REQUIRE (taken.replaceWithText ("another instance's file"));

    const auto op = real.run (startCropToFile (real.rig.context, zone.id));
    REQUIRE (op->status() == Operation::Status::done);
    CHECK (taken.loadFileAsString() == "another instance's file");
    const auto* sample = real.target.instrument.findSample (real.target.instrument.groups.back().zones.front().sampleId);
    REQUIRE (sample != nullptr);
    CHECK (juce::File (sample->absolutePath) != taken);
    CHECK (juce::File (sample->absolutePath).existsAsFile());
    CHECK_FALSE (juce::File (sample->absolutePath + ".part").exists());
}

namespace
{
    /** A preset of one zone on a 10 s noise file, saved by a processor of its own. */
    juce::File savedPreset (const juce::File& dir)
    {
        juce::AudioBuffer<float> audio (2, 48000 * 10);
        juce::Random r (1);
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < audio.getNumSamples(); ++k)
                audio.setSample (c, k, r.nextFloat() - 0.5f);
        const auto wav = dir.getChildFile ("a.wav");
        REQUIRE (agate::testing::writeWav (wav, audio, 48000.0, 24));

        const auto doc = dir.getChildFile ("Preset.agate");
        AgateProcessor p;
        p.prepareToPlay (48000.0, 512);
        juce::Random ids (3);
        auto instrument = engine::newInstrument (ids);
        instrument.samples.push_back (agate::testing::sampleRef ("s00000001", wav));
        instrument.groups[0].zones.push_back (agate::testing::zoneOf ("z00000001", "s00000001", 60));
        engine::assignHandles (instrument);
        p.setInstrumentData (instrument, {});
        REQUIRE (agate::testing::waitUntilSettled (p));
        REQUIRE (p.saveInstrumentFile (doc).wasOk());
        REQUIRE (agate::testing::waitUntilSettled (p));
        return doc;
    }

    size_t zonesIn (const engine::Instrument& i) { return i.groups.empty() ? 0 : i.groups[0].zones.size(); }
}

TEST_CASE ("Builder: a document that loads wins over operations and the undo history", "[build][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::TemporaryFile folder;
    REQUIRE (folder.getFile().createDirectory().wasOk());
    const auto doc = savedPreset (folder.getFile());

    SECTION ("An operation finishing while a preset loads changes nothing")
    {
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            AgateProcessor p;
            p.prepareToPlay (48000.0, 512);
            p.getInstrumentHost().loadFile (doc);
            const auto op = p.getBuilder().openAsInstrument();
            CHECK (op->status() == Operation::Status::failed);
            REQUIRE (agate::testing::waitUntilSettled (p));
            CHECK (zonesIn (p.getInstrumentData()) == 1);
        }
    }

    SECTION ("A load clears the undo history; a step pending over a load does nothing")
    {
        AgateProcessor p;
        p.prepareToPlay (48000.0, 512);
        auto& builder = p.getBuilder();
        auto i = p.getInstrumentData();
        i.ui.view = engine::UiView::quick;
        p.setInstrumentData (i, {});
        builder.openAsInstrument();
        REQUIRE (builder.undoManager().canUndo());

        // The step cannot apply over the load: JUCE then clears the history.
        p.getInstrumentHost().loadFile (doc);
        builder.undoManager().undo();
        CHECK_FALSE (builder.undoManager().canUndo());
        REQUIRE (agate::testing::waitUntilSettled (p));
        p.getInstrumentHost().service();
        CHECK (zonesIn (p.getInstrumentData()) == 1);
        CHECK_FALSE (builder.undoManager().canUndo());
    }
}

TEST_CASE ("Processor: saving while an edit's samples are located keeps the edit", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::TemporaryFile folder;
    REQUIRE (folder.getFile().createDirectory().wasOk());

    juce::AudioBuffer<float> audio (2, 48000 * 20);
    juce::Random r (1);
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < audio.getNumSamples(); ++k)
            audio.setSample (c, k, r.nextFloat() - 0.5f);

    for (int attempt = 0; attempt < 3; ++attempt)
    {
        const auto wav = folder.getFile().getChildFile ("new" + juce::String (attempt) + ".wav");
        REQUIRE (agate::testing::writeWav (wav, audio, 48000.0, 24));
        AgateProcessor p;
        p.prepareToPlay (48000.0, 512);
        juce::Random ids (3);
        auto instrument = engine::newInstrument (ids);
        instrument.samples.push_back (agate::testing::sampleRef ("s00000001", wav));
        instrument.groups[0].zones.push_back (agate::testing::zoneOf ("z00000001", "s00000001", 60));
        engine::assignHandles (instrument);
        p.setInstrumentData (instrument, {});

        const auto file = folder.getFile().getChildFile ("Saved" + juce::String (attempt) + ".agate");
        REQUIRE (p.saveInstrumentFile (file).wasOk());
        REQUIRE (agate::testing::waitUntilSettled (p));
        CHECK (zonesIn (p.getInstrumentData()) == 1);

        // The saved file holds the edit, its sample relative to the document.
        const auto read = formats::readDocumentFile (file);
        REQUIRE (read.result.wasOk());
        CHECK (zonesIn (read.instrument) == 1);
        REQUIRE (read.instrument.samples.size() == 1);
        CHECK (read.instrument.samples.front().path == wav.getFileName());
    }
}

TEST_CASE ("A file whose header claims more than it holds: the drop and both waveforms take what is there", "[build][claimed]")
{
    const agate::testing::ScratchFolder scratch ("agate-claimed");
    for (const auto& [name, bytes] : agate::testing::claimingFiles (30000))
    {
        INFO (name);
        const auto compressed = name.endsWith ("flac");
        const auto most = compressed ? (std::int64_t) bytes.getSize() * 8192 : (std::int64_t) bytes.getSize() / 4;
        const auto file = scratch.getFolder().getChildFile (name);
        REQUIRE (file.replaceWithData (bytes.getData(), bytes.getSize()));

        const auto probe = probeFile (file);
        REQUIRE (probe.ok);
        CHECK (probe.info.frames >= 30000);
        CHECK (probe.info.frames <= most);

        stream::SampleSource source;
        source.file = file;
        ui::QuickPeaks quick;
        quick.request (name, source);
        for (int i = 0; i < 1000 && ! quick.poll(); ++i)
            juce::Thread::sleep (5);
        REQUIRE (quick.summary() != nullptr);
        CHECK (quick.summary()->frames == probe.info.frames);

        ui::WavePeaks wave;
        wave.setFolder (scratch.getFolder().getChildFile ("peaks"));
        wave.peaks (source);
        REQUIRE (wave.waitUntilIdle (5000));
        const auto levels = wave.peaks (source);
        if (! compressed)
        {
            REQUIRE (levels != nullptr);
            CHECK (levels->frames == probe.info.frames);
        }
    }
}
