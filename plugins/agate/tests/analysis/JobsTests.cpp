// The job service and its client, the cache, header reading, crop and the zone edits
// (src/dsp/analysis/NOTES.md, Threading, jobs and the cache; Crop and fades; Where the root key comes from).

#include "analysis/AnalysisKit.h"
#include "dsp/analysis/AudioFile.h"
#include "dsp/analysis/Cache.h"
#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Drop.h"
#include "dsp/analysis/AutoLoop.h"
#include "dsp/analysis/Loudness.h"
#include "dsp/analysis/Onsets.h"
#include "dsp/analysis/Pitch.h"
#include "support/ClaimedLength.h"
#include "support/ScratchFolder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <limits>
#include <numbers>
#include <thread>

using namespace agate::analysis;
using Clock = std::chrono::steady_clock;

namespace
{
    std::shared_ptr<Service> makeService (int threads = 2, std::shared_ptr<ResultCache> cache = nullptr)
    {
        Stages stages;
        addPitchStages (stages);
        return std::make_shared<Service> (stages, threads, std::move (cache));
    }

    JobRequest requestFor (const juce::File& file, std::uint32_t kinds)
    {
        JobRequest r;
        r.sample.absolutePath = file.getFullPathName();
        r.kinds = kinds;
        return r;
    }

    juce::File excerptFile (const char* name) { return kit::testDataDir().getChildFile ("corpus").getChildFile (juce::String (name) + ".flac"); }

    /** Delivers until `count` callbacks ran or the time is up. */
    bool deliverUntil (Client& client, int& delivered, int count, double seconds = 60.0)
    {
        const auto until = Clock::now() + std::chrono::duration<double> (seconds);
        while (delivered < count && Clock::now() < until)
        {
            delivered += client.deliver();
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        return delivered >= count;
    }

    void writeWav (const juce::File& file, const std::vector<float>& x, double fs, const std::unordered_map<juce::String, juce::String>& metadata = {})
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (fs).withNumChannels (1).withBitsPerSample (24).withMetadataValues (metadata));
        REQUIRE (writer != nullptr);
        const float* channels[] = { x.data() };
        REQUIRE (writer->writeFromFloatArrays (channels, 1, (int) x.size()));
    }

    std::vector<float> paddedTone (double fs, double silenceBefore, double seconds, double silenceAfter)
    {
        std::vector<float> x ((std::size_t) ((silenceBefore + seconds + silenceAfter) * fs), 0.0f);
        const auto first = (std::size_t) (silenceBefore * fs);
        for (std::size_t i = 0; i < (std::size_t) (seconds * fs); ++i)
        {
            const auto t = (double) i / fs;
            x[first + i] = (float) (0.5 * std::exp (-t * 2.0) * std::sin (2.0 * std::numbers::pi * 220.0 * t + 0.7));
        }
        return x;
    }

    struct ChunkWriter
    {
        juce::MemoryOutputStream out;

        void chunk (const char* id, const juce::MemoryBlock& body)
        {
            out.write (id, 4);
            out.writeInt ((int) body.getSize());
            out.write (body.getData(), body.getSize());
            if (body.getSize() & 1)
                out.writeByte (0);
        }

        juce::MemoryBlock riff()
        {
            juce::MemoryOutputStream file;
            file.write ("RIFF", 4);
            file.writeInt ((int) out.getDataSize() + 4);
            file.write ("WAVE", 4);
            file.write (out.getData(), out.getDataSize());
            return file.getMemoryBlock();
        }
    };

    juce::MemoryBlock smplChunk (int unity, std::uint32_t fraction, int loops, int type, int start, int end)
    {
        juce::MemoryOutputStream b;
        for (int i = 0; i < 3; ++i)
            b.writeInt (0);
        b.writeInt (unity);
        b.writeInt ((int) fraction);
        b.writeInt (0);
        b.writeInt (0);
        b.writeInt (loops);
        b.writeInt (0);
        for (int l = 0; l < loops; ++l)
        {
            b.writeInt (0);
            b.writeInt (type);
            b.writeInt (start);
            b.writeInt (end);
            b.writeInt (0);
            b.writeInt (0);
        }
        return b.getMemoryBlock();
    }
}

TEST_CASE ("A job reads, analyses and delivers on the client's thread", "[analysis][jobs]")
{
    auto service = makeService();
    Client client (service);
    int delivered = 0;
    std::optional<JobResult> got;
    const auto id = client.submit (requestFor (excerptFile ("vsco-PSBassoon_A#1_v2_1"), JobKind::pitch | JobKind::loudness | JobKind::crop),
                                   [&] (const JobResult& r) { got = r; });
    CHECK (client.pending (id));
    REQUIRE (deliverUntil (client, delivered, 1));
    REQUIRE (got.has_value());
    CHECK (got->status == JobResult::Status::done);
    CHECK (got->id == id);
    CHECK (juce::exactlyEqual (got->rate, 44100.0));
    CHECK (got->pitch->rootKey == 46);
    CHECK (got->pitch->confident);
    CHECK (got->pitch->stableEnd > got->pitch->stableStart);
    CHECK (std::isfinite (got->loudness->integrated));
    CHECK (got->crop.has_value());
    CHECK_FALSE (client.pending (id));
    CHECK (juce::exactlyEqual (client.progress (id), 1.0f));
}

TEST_CASE ("A missing file or a kind without a stage fails with a reason", "[analysis][jobs]")
{
    auto service = makeService (1);
    Client client (service);
    std::vector<JobResult> got;
    client.submit (requestFor (juce::File ("/nonexistent/agate/x.wav"), JobKind::pitch), [&] (const JobResult& r) { got.push_back (r); });
    client.submit (requestFor (excerptFile ("vsco-UR1_C3_f_RR2"), JobKind::onsets), [&] (const JobResult& r) { got.push_back (r); });
    int delivered = 0;
    REQUIRE (deliverUntil (client, delivered, 2));
    for (const auto& r : got)
    {
        CHECK (r.status == JobResult::Status::failed);
        CHECK (r.why.isNotEmpty());
    }
}

namespace
{
/** Cancels a long pitch job in the tracker's loops; checks that it delivers nothing and returns the latency in ms. */
double cancelRunningPitchJob()
{
    juce::TemporaryFile temp (".wav");
    myzel::testing::PortableRandom rng (11);
    auto x = kit::tone (kit::ToneKind::vibrato, 110.0, 44100.0, rng);
    std::vector<float> long20;
    for (int i = 0; i < 10; ++i)
        long20.insert (long20.end(), x.begin(), x.end());
    writeWav (temp.getFile(), long20, 44100.0);

    auto service = makeService (1);
    Client client (service);
    std::optional<JobResult> got;
    Clock::time_point arrived;
    const auto id = client.submit (requestFor (temp.getFile(), JobKind::pitch), [&] (const JobResult& r) { got = r; arrived = Clock::now(); });
    // Let it reach the tracker's loops.
    std::this_thread::sleep_for (std::chrono::milliseconds (300));
    const auto cancelledAt = Clock::now();
    client.cancel (id);
    int delivered = 0;
    REQUIRE (deliverUntil (client, delivered, 1));
    CHECK (got->status == JobResult::Status::cancelled);
    CHECK_FALSE (got->pitch.has_value());
    return std::chrono::duration<double, std::milli> (arrived - cancelledAt).count();
}
} // namespace

TEST_CASE ("A cancelled job writes nothing", "[analysis][jobs]") { cancelRunningPitchJob(); }

TEST_CASE ("A cancel lands within 50 ms", "[analysis][jobs][paced]")
{
    const auto latency = cancelRunningPitchJob();
    INFO ("cancel latency " << latency << " ms");
    CHECK (latency < 50.0);
}

TEST_CASE ("A client closed during a job is never called back", "[analysis][jobs]")
{
    auto service = makeService (1);
    bool called = false;
    JobId id = 0;
    {
        Client client (service);
        id = client.submit (requestFor (excerptFile ("vsco-ViolaEns_susvib_B2_v2_1"), JobKind::pitch | JobKind::loudness), [&] (const JobResult&) { called = true; });
    }
    const auto until = Clock::now() + std::chrono::seconds (30);
    while (service->progress (id) < 1.0f && Clock::now() < until)
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    CHECK (juce::exactlyEqual (service->progress (id), 1.0f));
    CHECK_FALSE (called);

    // And a service destroyed with work queued finishes every job as cancelled.
    std::atomic<int> cancelled { 0 };
    {
        auto s = makeService (1);
        for (int i = 0; i < 4; ++i)
            s->submit (requestFor (excerptFile ("vsco-ViolaEns_susvib_B2_v2_1"), JobKind::pitch),
                       [&] (JobResult r) { cancelled += r.status == JobResult::Status::cancelled ? 1 : 0; });
    }
    CHECK (cancelled.load() >= 3);
}

TEST_CASE ("Urgent jobs jump the queue; one job per thread keeps the order", "[analysis][jobs]")
{
    std::mutex lock;
    std::vector<juce::String> order;
    std::atomic<bool> started { false }, release { false };
    Stages stages;
    stages.pitch = [&] (StageContext& c)
    {
        // The first job holds the only worker until the other two are queued.
        started = true;
        while (! release.load())
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        const std::lock_guard<std::mutex> g (lock);
        order.push_back (juce::File (c.request.sample.absolutePath).getFileNameWithoutExtension());
    };
    auto service = std::make_shared<Service> (stages, 1);
    Client client (service);
    for (const auto* name : { "vsco-UR1_C3_f_RR2", "nsynth-reed_acoustic_018-085-100", "nsynth-brass_acoustic_006-034-100" })
    {
        auto r = requestFor (excerptFile (name), JobKind::pitch);
        r.urgent = juce::String (name).startsWith ("nsynth-brass");
        client.submit (r, [] (const JobResult&) {});
        while (! started.load())
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }
    release = true;
    int delivered = 0;
    REQUIRE (deliverUntil (client, delivered, 3));
    REQUIRE (order.size() == 3);
    CHECK (order[0] == "vsco-UR1_C3_f_RR2");
    CHECK (order[1] == "nsynth-brass_acoustic_006-034-100");
    CHECK (order[2] == "nsynth-reed_acoustic_018-085-100");
}

TEST_CASE ("The cache serves the option-independent kinds by fingerprint and region", "[analysis][jobs][cache]")
{
    std::atomic<int> runs { 0 };
    Stages stages;
    addPitchStages (stages);
    auto pitch = stages.pitch;
    stages.pitch = [&, pitch] (StageContext& c) { ++runs; pitch (c); };
    auto cache = std::make_shared<MemoryCache>();
    auto service = std::make_shared<Service> (stages, 1, cache);
    Client client (service);

    auto r = requestFor (excerptFile ("nsynth-brass_acoustic_006-034-100"), JobKind::pitch | JobKind::loudness);
    r.sample.fingerprint = { 12345, 0x1234abcdULL };
    std::vector<JobResult> got;
    client.submit (r, [&] (const JobResult& x) { got.push_back (x); });
    client.submit (r, [&] (const JobResult& x) { got.push_back (x); });
    auto region = r;
    region.start = 1000;
    client.submit (region, [&] (const JobResult& x) { got.push_back (x); });
    int delivered = 0;
    REQUIRE (deliverUntil (client, delivered, 3));
    CHECK (runs.load() == 2);
    CHECK (cache->size() == 4);
    CHECK (juce::exactlyEqual (got[1].pitch->f0, got[0].pitch->f0));
    CHECK (juce::exactlyEqual (got[1].loudness->integrated, got[0].loudness->integrated));
    CHECK (got[1].frames == got[0].frames);

    CacheKey k { { 12345, 0x1234abcdULL }, 0, -1, JobKind::pitch };
    CHECK (k.fileName() == "00/000000001234abcd-12345-0_-1-pitch.agac");
    // An unknown fingerprint never caches.
    CHECK_FALSE (CacheKey {}.valid());
}

TEST_CASE ("Edit counters lock the groups the user changed", "[analysis][jobs]")
{
    ZoneEditCounters c;
    const auto atSubmission = c;
    ++c[FieldGroup::region];
    ++c[FieldGroup::ranges];
    CHECK (c.changedSince (atSubmission) == (FieldGroup::region | FieldGroup::ranges));

    agate::engine::Zone z;
    z.rootKey = 50;
    RootChoice choice;
    choice.rootKey = 62;
    choice.fineTune = 3.0f;
    // A choice no source made (its default 60) never moves a root.
    applyRoot (z, RootChoice {}, 0);
    CHECK (z.rootKey == 50);
    choice.source = RootSource::analysis;
    applyRoot (z, choice, FieldGroup::rootAndTune);
    CHECK (z.rootKey == 50);
    applyRoot (z, choice, 0);
    CHECK (z.rootKey == 62);
    CHECK (juce::exactlyEqual (z.fineTune, 3.0f));

    z.loop.mode = agate::engine::LoopMode::forward;
    z.loop.start = 10;
    z.loop.end = 500;
    CropResult crop { 100, 1000, 44, 44, false };
    CHECK_FALSE (applyCrop (z, crop, FieldGroup::region));
    CHECK (z.start == 0);
    CHECK (applyCrop (z, crop, 0));
    CHECK (z.start == 100);
    CHECK (z.fadeOut == 44);
    CHECK (z.loop.mode == agate::engine::LoopMode::off);
}

TEST_CASE ("WAV header chunks: smpl, inst and acid", "[analysis][header]")
{
    {
        ChunkWriter w;
        // Fraction ½: the sample sits 50 cents above its unity note, so the zone tunes −50.
        w.chunk ("smpl", smplChunk (62, 0x80000000u, 1, 0, 100, 199));
        const auto bytes = w.riff();
        const auto h = readWavHeader (bytes.getData(), bytes.getSize(), 1000);
        CHECK (h.unityNote == 62);
        CHECK (h.fineTune == Catch::Approx (-50.0f));
        REQUIRE (h.loop.has_value());
        CHECK (h.loop->mode == agate::engine::LoopMode::forward);
        CHECK (h.loop->start == 100);
        CHECK (h.loop->end == 200);
    }
    {
        // Unity 0 and a loop over the whole file: an editor's defaults, read as unset.
        ChunkWriter w;
        w.chunk ("smpl", smplChunk (0, 0, 1, 0, 0, 999));
        const auto bytes = w.riff();
        const auto h = readWavHeader (bytes.getData(), bytes.getSize(), 1000);
        CHECK_FALSE (h.unityNote.has_value());
        CHECK_FALSE (h.loop.has_value());
    }
    {
        ChunkWriter w;
        juce::MemoryBlock inst (7);
        auto* p = static_cast<unsigned char*> (inst.getData());
        p[0] = 48;
        p[1] = (unsigned char) (signed char) -7;
        p[2] = 0;
        p[3] = 40;
        p[4] = 52;
        p[5] = 1;
        p[6] = 64;
        w.chunk ("inst", inst);
        juce::MemoryOutputStream acid;
        acid.writeInt (1);              // one shot
        acid.writeShort (0);
        acid.writeShort (0);
        acid.writeFloat (0.0f);
        acid.writeInt (8);
        acid.writeShort (4);
        acid.writeShort (4);
        acid.writeFloat (96.5f);
        w.chunk ("acid", acid.getMemoryBlock());
        const auto bytes = w.riff();
        const auto h = readWavHeader (bytes.getData(), bytes.getSize(), 1000);
        CHECK (h.unityNote == 48);
        CHECK (juce::exactlyEqual (h.fineTune, -7.0f));
        CHECK (h.keys == agate::engine::IntRange { 40, 52 });
        CHECK (h.velocity == agate::engine::IntRange { 1, 64 });
        CHECK (h.tempo == Catch::Approx (96.5));
        CHECK (h.beats == Catch::Approx (8.0));
        CHECK (h.oneShot);
    }
    {
        // Both chunks: smpl wins.
        ChunkWriter w;
        juce::MemoryBlock inst (7, true);
        static_cast<unsigned char*> (inst.getData())[0] = 40;
        w.chunk ("inst", inst);
        w.chunk ("smpl", smplChunk (41, 0, 0, 0, 0, 0));
        const auto bytes = w.riff();
        CHECK (readWavHeader (bytes.getData(), bytes.getSize(), 1000).unityNote == 41);
    }
}

TEST_CASE ("A WAV written by JUCE with smpl metadata reads back through the file path", "[analysis][header]")
{
    juce::TemporaryFile temp (".wav");
    std::unordered_map<juce::String, juce::String> metadata { { "MidiUnityNote", "57" }, { "MidiPitchFraction", "0" },
                                                              { "NumSampleLoops", "1" }, { "Loop0Type", "1" },
                                                              { "Loop0Start", "1000" }, { "Loop0End", "1999" } };
    writeWav (temp.getFile(), std::vector<float> (44100, 0.1f), 44100.0, metadata);
    const auto h = readHeader (temp.getFile(), 44100);
    CHECK (h.unityNote == 57);
    REQUIRE (h.loop.has_value());
    CHECK (h.loop->mode == agate::engine::LoopMode::alternate);
    CHECK (h.loop->start == 1000);
    CHECK (h.loop->end == 2000);
}

TEST_CASE ("Crop finds the ends, snaps to zero crossings and fades 1 ms", "[analysis][crop]")
{
    constexpr double fs = 48000.0;
    const auto x = paddedTone (fs, 0.3, 1.0, 0.4);
    Audio a;
    a.rate = fs;
    a.channels = { x };
    a.mono = x;
    const auto c = findCrop (a, -60.0f);
    CHECK_FALSE (c.silent);
    // The tone starts at 0.3 s; the start sits 5–6 ms before it (pre-roll, then a zero crossing within 1 ms).
    CHECK (c.start <= (std::int64_t) (0.295 * fs));
    CHECK (c.start >= (std::int64_t) (0.294 * fs) - 1);
    // exp (−2t) reaches −60 dB re its peak near 3.45 s, past the tone's end at 1.3 s: the end is the tone's end plus up to 2 ms.
    CHECK (c.end >= (std::int64_t) (1.3 * fs));
    CHECK (c.end <= (std::int64_t) (1.303 * fs));
    CHECK (c.fadeIn == 48);
    CHECK (c.fadeOut == 48);

    // A region keeps file frames.
    a.offset = 1000;
    const auto shifted = findCrop (a, -60.0f);
    CHECK (shifted.start == c.start + 1000);

    Audio silent;
    silent.rate = fs;
    silent.channels = { std::vector<float> (4800, 0.0f) };
    silent.mono = silent.channels[0];
    CHECK (findCrop (silent).silent);
}

TEST_CASE ("Crop to new file writes beside the source and never changes it", "[analysis][crop]")
{
    constexpr double fs = 44100.0;
    const agate::testing::ScratchFolder scratch ("agate-crop");
    const auto& dir = scratch.getFolder();
    const auto source = dir.getChildFile ("tone.wav");
    writeWav (source, paddedTone (fs, 0.2, 0.5, 0.2), fs);
    juce::MemoryBlock before;
    source.loadFileAsData (before);

    FileInfo info;
    juce::String why;
    const auto audio = readAudio (source, 0, -1, info, why);
    REQUIRE (audio.has_value());
    const auto crop = findCrop (*audio);

    CropFileRequest request;
    request.source = source;
    request.destination = dir.getChildFile ("tone cropped.wav");
    request.crop = crop;
    request.rootKey = 57;
    request.loop = agate::engine::LoopSettings { agate::engine::LoopMode::forward, crop.start + 1000, crop.start + 5000 };
    CHECK (writeCroppedFile (request).isEmpty());

    juce::MemoryBlock after;
    source.loadFileAsData (after);
    CHECK (after == before);

    const auto cropped = readAudio (request.destination, 0, -1, info, why);
    REQUIRE (cropped.has_value());
    CHECK (info.bits == 24);
    CHECK (cropped->frames() == crop.end - crop.start);
    CHECK (juce::exactlyEqual (cropped->mono.front(), 0.0f));
    const auto h = readHeader (request.destination, cropped->frames());
    CHECK (h.unityNote == 57);
    REQUIRE (h.loop.has_value());
    CHECK (h.loop->start == 1000);
    CHECK (h.loop->end == 5000);

    auto same = request;
    same.destination = source;
    CHECK (writeCroppedFile (same).isNotEmpty());
}

TEST_CASE ("Stage cost on the committed excerpts", "[.perf][analysis]")
{
    double pitchS = 0.0, loudS = 0.0, cropS = 0.0, readS = 0.0, onsetS = 0.0, loopS = 0.0, audioS = 0.0;
    for (const auto* name : { "vsco-PSBassoon_A#1_v2_1", "vsco-LLVln_ArcoVib_G4_f", "vsco-ViolaEns_susvib_B2_v2_1", "vsco-UR1_C3_f_RR2",
                              "nsynth-keyboard_acoustic_004-026-100", "nsynth-reed_acoustic_018-085-100" })
    {
        auto t0 = Clock::now();
        const auto a = kit::loadExcerpt (name);
        REQUIRE (a.has_value());
        auto t1 = Clock::now();
        const auto detail = analysePitch (a->mono, a->rate);
        auto t2 = Clock::now();
        (void) measureLoudness (*a);
        auto t3 = Clock::now();
        (void) findCrop (*a);
        auto t4 = Clock::now();
        JobRequest request;
        JobResult result;
        result.pitch = detail.result;
        StageContext context { *a, request, result, {}, nullptr };
        runOnsetStage (context);
        auto t5 = Clock::now();
        runLoopStage (context);
        auto t6 = Clock::now();
        using S = std::chrono::duration<double>;
        readS += S (t1 - t0).count();
        pitchS += S (t2 - t1).count();
        loudS += S (t3 - t2).count();
        cropS += S (t4 - t3).count();
        onsetS += S (t5 - t4).count();
        loopS += S (t6 - t5).count();
        audioS += (double) a->frames() / a->rate;
    }
    WARN ("audio " << audioS << " s: read " << readS << " s, pitch " << pitchS << " s, loudness " << loudS << " s, crop " << cropS
                   << " s, onsets " << onsetS << " s, loop " << loopS << " s");
}

TEST_CASE ("A cancel after the worker finished still reaches the callback as cancelled", "[analysis][jobs]")
{
    Stages stages;
    stages.pitch = [] (StageContext&) {};
    auto service = std::make_shared<Service> (stages, 1, nullptr);
    Client client (service);

    JobRequest request;
    request.sample.absolutePath = juce::String (AGATE_TEST_DATA_DIR) + "/corpus/vsco-PSBassoon_A#1_v2_1.flac";
    request.kinds = pitch;

    std::optional<JobResult::Status> got;
    const auto id = client.submit (request, [&] (const JobResult& r) { got = r.status; });
    for (int i = 0; i < 500 && service->progress (id) < 1.0f; ++i)
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
    std::this_thread::sleep_for (std::chrono::milliseconds (50));

    client.cancel (id);
    client.deliver();
    REQUIRE (got.has_value());
    CHECK (*got == JobResult::Status::cancelled);
}

TEST_CASE ("Reading a file stops at a cancel", "[analysis][jobs]")
{
    const std::atomic<bool> cancelled { true };
    FileInfo info;
    juce::String why;
    const juce::File file (juce::String (AGATE_TEST_DATA_DIR) + "/corpus/vsco-PSBassoon_A#1_v2_1.flac");
    CHECK_FALSE (readAudio (file, 0, -1, info, why, CancelToken { &cancelled }).has_value());
    CHECK (why == "cancelled");
    CHECK (readAudio (file, 0, -1, info, why).has_value());
}

TEST_CASE ("A file at a sample rate the analysis cannot work at is refused with the reason", "[analysis][jobs][rates]")
{
    Stages stages;
    addPitchStages (stages);
    addTimeStages (stages);
    auto service = std::make_shared<Service> (stages, 1, nullptr);
    Client client (service);

    myzel::testing::PortableRandom rng (3);
    const auto x = kit::tone (kit::ToneKind::harmonic, 220.0, 44100.0, rng);
    const std::vector<float> audio (x.begin(), x.begin() + 40000);

    for (const auto rate : { 1.0, 20.0, 99.0, 100.0, 300.0, 400.0, 999.0, 3000.0, 768000.0, 1.0e6, 60.0e6, 100.0e6 })
    {
        INFO (rate << " Hz");
        juce::TemporaryFile temp (".wav");
        writeWav (temp.getFile(), rate < 100.0 ? std::vector<float> (audio.begin(), audio.begin() + 1500) : audio, rate);
        std::optional<JobResult> got;
        int delivered = 0;
        client.submit (requestFor (temp.getFile(), JobKind::pitch | JobKind::loudness | JobKind::crop | JobKind::onsets | JobKind::loop),
                       [&] (const JobResult& r) { got = r; });
        REQUIRE (deliverUntil (client, delivered, 1));
        const auto works = rate >= 100.0 && rate <= 1.0e6;
        CHECK ((got->status == JobResult::Status::done) == works);
        if (works)
            CHECK (std::isfinite (got->loudness->integrated));
        else
            CHECK (got->why.contains ("sample rate"));
    }
}

TEST_CASE ("The analysis reads NaN, infinity and huge values as 0", "[analysis][jobs][badsamples]")
{
    const auto inf = std::numeric_limits<float>::infinity();
    juce::AudioBuffer<float> audio (2, 1000);
    for (int i = 0; i < 1000; ++i)
        for (int c = 0; c < 2; ++c)
            audio.setSample (c, i, 0.25f);
    const std::pair<int, float> bad[] { { 10, std::numeric_limits<float>::quiet_NaN() }, { 20, inf }, { 30, -inf }, { 40, 3.0e38f } };
    for (const auto& [at, v] : bad)
        audio.setSample (0, at, v);

    juce::TemporaryFile temp (".wav");
    {
        std::unique_ptr<juce::OutputStream> out (temp.getFile().createOutputStream().release());
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (32)
                                                    .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, 1000));
    }

    const auto read = kit::loadFile (temp.getFile());
    REQUIRE (read.has_value());
    for (const auto& [at, v] : bad)
    {
        CHECK (juce::exactlyEqual (read->channels[0][(std::size_t) at], 0.0f));
        CHECK (juce::exactlyEqual (read->channels[1][(std::size_t) at], 0.25f));
        CHECK (juce::exactlyEqual (read->mono[(std::size_t) at], 0.125f));
    }
    CHECK (juce::exactlyEqual (read->mono[11], 0.25f));
}

TEST_CASE ("The analysis reads what a file holds, whatever its header claims", "[analysis][jobs][claimed]")
{
    // Within the 30 minutes the analysis takes: 29 of them claimed, a thousand frames there.
    const auto bytes = agate::testing::claimingRf64 (1000, 48000 * 60 * 29);
    juce::TemporaryFile temp (".wav");
    REQUIRE (temp.getFile().replaceWithData (bytes.getData(), bytes.getSize()));

    FileInfo info;
    juce::String why;
    const auto audio = readAudio (temp.getFile(), 0, -1, info, why);
    REQUIRE (audio.has_value());
    REQUIRE (info.frames >= 1000);
    CHECK (info.frames <= (std::int64_t) bytes.getSize() / 4);
    CHECK ((std::int64_t) audio->mono.size() == info.frames);
    CHECK (juce::exactlyEqual (audio->channels[0][999], 1000.0f / 32768.0f));
}
