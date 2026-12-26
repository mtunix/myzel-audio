// The load path (../../src/dsp/stream/NOTES.md, Load): every format to float, the first two channels,
// padding, plane E to the bit and plane O as the half-band, regions merged and capped; the store's
// versions, sharing and failures.

#include "StreamHarness.h"
#include "support/ClaimedLength.h"

#include "common/dsp/Oversampler2x.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstring>
#include <limits>

using namespace agate::stream;
using namespace agate::stream::testing;

namespace
{
    struct Format
    {
        const char* name;
        int bits;
        bool floatingPoint;
    };

    std::unique_ptr<juce::AudioFormat> formatFor (const juce::String& name)
    {
        if (name.startsWith ("wav"))
            return std::make_unique<juce::WavAudioFormat>();
        if (name.startsWith ("aiff"))
            return std::make_unique<juce::AiffAudioFormat>();
        if (name.startsWith ("flac"))
            return std::make_unique<juce::FlacAudioFormat>();
        return std::make_unique<juce::OggVorbisAudioFormat>();
    }

    juce::String extensionFor (const juce::String& name)
    {
        return name.startsWith ("wav") ? ".wav" : name.startsWith ("aiff") ? ".aiff" : name.startsWith ("flac") ? ".flac" : ".ogg";
    }

    /** A scratch folder of real files for the readers that open paths. */
    struct TempFolder
    {
        TempFolder() : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-stream-tests-" + juce::String (juce::Random::getSystemRandom().nextInt64())))
        {
            folder.createDirectory();
        }

        ~TempFolder() { folder.deleteRecursively(); }

        juce::File folder;
    };

    /** Every frame of every region, padding included, both planes, against the reference. */
    long compareRegions (const SampleData& data, const juce::AudioBuffer<float>& ref, float oddTolerance = 0.0f)
    {
        long bad = 0;
        for (int r = 0; r < data.numRegions; ++r)
        {
            const auto& region = data.regions[(size_t) r];
            for (int c = 0; c < data.channels; ++c)
                for (auto f = region.readableFirst(); f < region.readableEnd(); ++f)
                {
                    if (! juce::exactlyEqual (region.even[(size_t) c][f - region.first], referenceEven (ref, c, f)))
                        ++bad;
                    if (std::abs (region.odd[(size_t) c][f - region.first] - referenceOdd (ref, c, f)) > oddTolerance)
                        ++bad;
                }
        }
        return bad;
    }
} // namespace

TEST_CASE ("Load: every format decodes to its reader's float output, a mono file stays mono, more channels keep two", "[load]")
{
    const auto format = GENERATE (Format { "wav16", 16, false }, Format { "wav24", 24, false }, Format { "wav32f", 32, true },
                                  Format { "aiff16", 16, false }, Format { "aiff24", 24, false }, Format { "flac16", 16, false },
                                  Format { "flac24", 24, false }, Format { "ogg", 16, false });
    const auto channels = GENERATE (1, 2, 4);
    INFO (format.name << ", " << channels << " channels");

    // Ogg Vorbis is not written beyond two channels by JUCE's writer.
    if (juce::String (format.name) == "ogg" && channels > 2)
        return;

    TempFolder temp;
    auto fmt = formatFor (format.name);
    const auto bytes = encodeAudio (*fmt, testSignal (channels, 30000, 7u), 44100.0, format.bits, format.floatingPoint, 5);
    REQUIRE (bytes.getSize() > 0);
    const auto path = temp.folder.getChildFile (juce::String ("sample") + extensionFor (format.name));
    REQUIRE (path.replaceWithData (bytes.getData(), bytes.getSize()));

    LoaderOptions options;
    options.threaded = false;
    auto loader = std::make_shared<Loader> (options);
    Store store (loader, makeFileReaderSource(), false);

    SampleSource source;
    source.file = path;
    auto data = store.request (source, wholePlan(), {});
    loader->serviceUntilIdle();
    REQUIRE (store.deliver() == 1);
    REQUIRE (data->isReady());

    const auto ref = decodeAll (bytes);
    CHECK (data->channels == std::min (channels, 2));
    CHECK (data->frames == ref.getNumSamples());
    CHECK (juce::exactlyEqual (data->fileRate, 44100.0));
    CHECK (data->wholeFile);
    REQUIRE (data->numRegions == 1);
    CHECK (compareRegions (*data, ref) == 0);

    // The 16-bit and 24-bit integers survive in float exactly: their scaling is a power of two.
    if (format.bits <= 24 && ! format.floatingPoint && juce::String (format.name) != "ogg")
    {
        const auto scale = (double) (1 << (format.bits - 1));
        long notInteger = 0;
        for (int i = 0; i < ref.getNumSamples(); ++i)
            if (const auto v = (double) ref.getSample (0, i) * scale; ! juce::exactlyEqual (v, std::round (v)))
                ++notInteger;
        CHECK (notInteger == 0);
    }
}

TEST_CASE ("Load: padding carries the file's neighbours on both sides, zeros beyond the file", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("pad", 40000, 2, 3u));

    SamplePlan plan;
    plan.resident = { { 0, 500 }, { 20000, 21000 }, { 39500, 40000 } };
    auto data = rig.load (file, plan);
    REQUIRE (data->isReady());
    REQUIRE (data->numRegions == 3);
    CHECK (data->regions[0].readableFirst() == -padFrames);
    CHECK (data->regions[2].readableEnd() == 40000 + padFrames);
    CHECK (compareRegions (*data, file.reference) == 0);
    CHECK (juce::exactlyEqual (data->regions[0].even[0][-1], 0.0f));
    CHECK (juce::exactlyEqual (data->regions[2].even[1][40000 + padFrames - 1 - 39500], 0.0f));
    CHECK (data->residentBytes == (std::int64_t) (500 + 1000 + 500 + 6 * padFrames) * 2 * 2 * 4);
}

TEST_CASE ("Load: plane E is the file and plane O the half-band's filtered phase", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("halfband", 20000, 1, 11u));
    auto data = rig.load (file, wholePlan());
    REQUIRE (data->isReady());

    // LinearPhaseHalfBand<47>::upsample() at input m gives the copy E[m − 47] and the filtered sample at m − 47.5.
    myzel::dsp::LinearPhaseHalfBand<47> filter (135.7);
    const auto& r = data->regions[0];
    double worstOdd = 0.0;
    long copies = 0;
    for (int m = 0; m < 20000 + 48; ++m)
    {
        double filtered = 0.0, copy = 0.0;
        filter.upsample (m < 20000 ? (double) file.reference.getSample (0, m) : 0.0, filtered, copy);
        if (m >= 47 && ! juce::exactlyEqual ((float) copy, r.even[0][m - 47]))
            ++copies;
        if (m >= 48)
            worstOdd = std::max (worstOdd, std::abs ((double) r.odd[0][m - 48] - filtered));
    }

    CHECK (copies == 0);
    INFO ("plane O against upsample(): worst difference " << worstOdd);
    CHECK (worstOdd < 1.0e-7);
}

TEST_CASE ("Load: resident ranges closer than a chunk merge, and a file keeps at most eight regions", "[load]")
{
    const auto c = chunkFramesFor (ringFramesFor (48000.0));
    CHECK (c == 8192);

    auto merged = mergeRanges ({ { 0, 100 }, { 100 + c - 1, 200 + c }, { 50000, 50010 } }, 1000000, c);
    REQUIRE (merged.size() == 2);
    CHECK (merged[0].first == 0);
    CHECK (merged[0].end == 200 + c);

    merged = mergeRanges ({ { -500, 300 }, { 900000, 2000000 }, { 400, 300 } }, 1000000, c);
    REQUIRE (merged.size() == 2);
    CHECK (merged[0].first == 0);
    CHECK (merged[1].end == 1000000);

    std::vector<FrameRange> twelve;
    for (int i = 0; i < 12; ++i)
        twelve.push_back ({ i * 30000 + (i % 3) * 5000, i * 30000 + (i % 3) * 5000 + 100 });
    merged = mergeRanges (twelve, 1000000, c);
    CHECK (merged.size() == (size_t) maxRegions);
    for (const auto& r : twelve)
        CHECK (std::any_of (merged.begin(), merged.end(), [&] (const FrameRange& m) { return r.first >= m.first && r.end <= m.end; }));

    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("twelve", 400000, 1, 5u));
    SamplePlan plan;
    plan.resident = twelve;
    auto data = rig.load (file, plan);
    REQUIRE (data->isReady());
    CHECK (data->numRegions == maxRegions);
    CHECK (compareRegions (*data, file.reference) == 0);
}

TEST_CASE ("Load: the store shares a version that holds the plan and loads a new one that does not", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("share", 200000, 2, 9u));

    int called = 0;
    auto a = rig.store->request (file.source, headPlan (32768), [&] { ++called; });
    auto b = rig.store->request (file.source, headPlan (10000), [&] { ++called; });
    CHECK (a == b);
    CHECK_FALSE (a->isReady());

    rig.loader->serviceUntilIdle();
    CHECK (called == 0);
    CHECK (rig.store->deliver() == 1);
    CHECK (called == 2);
    REQUIRE (a->isReady());

    // Ready: no callback, the same version.
    auto c = rig.store->request (file.source, headPlan (20000), [&] { ++called; });
    CHECK (c == a);
    CHECK (called == 2);

    SamplePlan loop = headPlan (32768);
    loop.resident.push_back ({ 150000, 160000 });
    auto d = rig.store->request (file.source, loop, {});
    CHECK (d != a);
    CHECK (d->fileId == a->fileId);
    CHECK (rig.store->liveVersions (file.source) == 2);

    a.reset();
    b.reset();
    c.reset();
    rig.loader->serviceUntilIdle();
    rig.store->deliver();
    CHECK (d->isReady());
    CHECK (rig.store->liveVersions (file.source) == 1);

    // A plan the newer version holds gets it; whole files are their own versions.
    CHECK (rig.store->request (file.source, headPlan (1000), {}) == d);
    auto whole = rig.store->request (file.source, wholePlan(), {});
    CHECK (whole != d);
    rig.loader->serviceUntilIdle();
    rig.store->deliver();
    REQUIRE (whole->isReady());
    CHECK (whole->wholeFile);
    CHECK (rig.store->request (file.source, loop, {}) == whole);
}

TEST_CASE ("Load: a file shorter than the head plus a chunk loads whole", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("short", 40000, 1, 2u));
    auto plan = headPlan (32768);
    plan.wholeFileUpTo = 32768 + 8192;
    auto data = rig.load (file, plan);
    REQUIRE (data->isReady());
    CHECK (data->wholeFile);
    CHECK (data->numRegions == 1);
    CHECK (data->regions[0].count == 40000);
}

TEST_CASE ("Load: a file that cannot be read fails, and a failed version is never handed out again", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    Rig rig (options);

    SampleSource missing;
    missing.file = juce::File ("/agate-stream-test/missing.wav");
    int called = 0;
    auto a = rig.store->request (missing, headPlan (1000), [&] { ++called; });
    rig.loader->serviceUntilIdle();
    CHECK (rig.store->deliver() == 1);
    CHECK (called == 1);
    CHECK_FALSE (a->isReady());
    CHECK (rig.store->errorOf (*a).isNotEmpty());

    auto& file = rig.add (makeTestFile ("fails", 100000, 1, 4u));
    file.faults->failFrom = 5000;
    auto b = rig.load (file, headPlan (32768));
    CHECK_FALSE (b->isReady());
    CHECK (rig.store->errorOf (*b).isNotEmpty());

    file.faults->failFrom = -1;
    auto c = rig.load (file, headPlan (32768));
    CHECK (c != b);
    CHECK (c->isReady());
    CHECK (compareRegions (*c, file.reference) == 0);
}

TEST_CASE ("Load: a version nobody holds stops loading", "[load]")
{
    LoaderOptions options;
    options.threaded = false;
    options.loadStepFrames = 4096;
    Rig rig (options);
    auto& file = rig.add (makeTestFile ("dropped", 300000, 2, 6u));

    std::weak_ptr<const SampleData> weak;
    {
        auto data = rig.store->request (file.source, wholePlan(), {});
        weak = data;
        rig.loader->service();
        rig.loader->service();
    }

    const auto readsBefore = file.faults->reads.load();
    rig.loader->serviceUntilIdle();
    CHECK (weak.expired());
    CHECK (file.faults->reads.load() - readsBefore <= 1);
    CHECK (rig.loader->idle());
}

TEST_CASE ("Load: NaN, infinity and huge values load as 0, resident and streamed, everything else to the bit", "[load][badsamples]")
{
    auto clean = testSignal (2, 150000, 77u);
    // Values a clean float file may hold: over full scale, a denormal, a negative zero.
    clean.setSample (0, 10, 40000.0f);
    clean.setSample (0, 11, std::numeric_limits<float>::denorm_min());
    clean.setSample (0, 12, -0.0f);
    auto broken = clean, silenced = clean;
    const auto inf = std::numeric_limits<float>::infinity();
    const float bad[] { std::numeric_limits<float>::quiet_NaN(), inf, -inf, std::numeric_limits<float>::max(), -3.0e38f };
    int at = 0;
    for (int f = 100; f < 150000; f += 7001)
    {
        broken.setSample (at % 2, f, bad[at % 5]);
        silenced.setSample (at % 2, f, 0.0f);
        ++at;
    }

    juce::WavAudioFormat wav;
    const auto fileOf = [&] (const char* name, const juce::AudioBuffer<float>& audio)
    {
        TestFile f;
        f.source.file = juce::File ("/agate-stream-test/" + juce::String (name) + ".wav");
        f.faults = std::make_shared<FaultFile> (encodeAudio (wav, audio, 48000.0, 32, true), 1u);
        f.reference = silenced;
        return f;
    };

    for (const auto* name : { "clean", "broken" })
    {
        INFO (name);
        LoaderOptions options;
        options.threaded = false;
        Rig rig (options);
        auto& file = rig.add (fileOf (name, name[0] == 'c' ? silenced : broken));
        auto streamed = rig.load (file, headPlan (1000));
        auto whole = rig.load (file, wholePlan());
        REQUIRE (streamed->isReady());
        REQUIRE (whole->isReady());
        CHECK (compareRegions (*whole, silenced) == 0);
        CHECK (std::memcmp (whole->regions[0].even[0], silenced.getReadPointer (0), sizeof (float) * 150000) == 0);

        auto& pool = rig.makePool (1);
        auto* ring = rig.port->startStream (pool, *streamed, 0, 1);
        REQUIRE (ring != nullptr);
        SampleView view (streamed.get(), ring);
        long wrong = 0;
        std::int64_t done = ring->firstFrame.load();
        for (int step = 0; step < 1000 && done < 150000; ++step)
        {
            rig.loader->serviceUntilIdle();
            for (; done < ring->hi.load(); ++done)
            {
                FrameRun run;
                REQUIRE (view.find (done, run));
                for (int c = 0; c < 2; ++c)
                    if (! juce::exactlyEqual (*run.evenAt (c, done), referenceEven (silenced, c, done))
                        || ! juce::exactlyEqual (*run.oddAt (c, done), referenceOdd (silenced, c, done)))
                        ++wrong;
            }
            view.keep (done - padFrames, done + padFrames + 1);
        }
        CHECK (done >= 150000);
        CHECK (wrong == 0);
    }
}

TEST_CASE ("Load: a header that claims more than its file holds loads what is there", "[load][claimed]")
{
    constexpr int held = 1000;
    TempFolder temp;
    for (const auto& [name, bytes] : agate::testing::claimingFiles (held))
    {
        INFO (name);
        SampleSource source;
        source.file = temp.folder.getChildFile (name);
        REQUIRE (source.file.replaceWithData (bytes.getData(), bytes.getSize()));

        const auto reader = makeFileReaderSource()->open (source);
        REQUIRE (reader != nullptr);
        CHECK (reader->lengthInFrames >= held);
        // PCM to a header's worth of frames; a compressed file to what its codec could pack into its bytes.
        const auto compressed = name.endsWith ("flac");
        REQUIRE (reader->lengthInFrames <= (compressed ? (std::int64_t) bytes.getSize() * 8192 : (std::int64_t) bytes.getSize() / 4));
        if (compressed)
            continue;

        LoaderOptions options;
        options.threaded = false;
        auto loader = std::make_shared<Loader> (options);
        Store store (loader, makeFileReaderSource(), false);
        const auto data = store.request (source, wholePlan(), {});
        loader->serviceUntilIdle();
        REQUIRE (store.deliver() == 1);
        REQUIRE (data->isReady());
        REQUIRE (data->numRegions == 1);
        CHECK (data->residentBytes < 100000);
        if (! name.endsWith ("wav"))
            continue;   // the AIFF's sound chunk was refused: only its length is Agate's to bound
        const auto audio = agate::testing::rampAudio (held);
        CHECK (std::memcmp (data->regions[0].even[0], audio.getReadPointer (0), sizeof (float) * held) == 0);
        CHECK (std::memcmp (data->regions[0].even[1], audio.getReadPointer (1), sizeof (float) * held) == 0);
    }
}

TEST_CASE ("Load: a WAV whose data chunk is longer than the file is refused", "[load][claimed]")
{
    TempFolder temp;
    SampleSource source;
    source.file = temp.folder.getChildFile ("claims.wav");
    const auto bytes = agate::testing::claimingWav (1000, 1000000000u);
    REQUIRE (source.file.replaceWithData (bytes.getData(), bytes.getSize()));
    const auto reader = makeFileReaderSource()->open (source);
    CHECK ((reader == nullptr || reader->lengthInFrames == 0));
}

TEST_CASE ("Load: the longest file its bytes can hold keeps its length", "[load][claimed]")
{
    // Silence is what a codec packs tightest: ten minutes in a few kilobytes.
    TempFolder temp;
    juce::AudioBuffer<float> silence (1, 48000 * 600);
    silence.clear();
    for (const auto* name : { "wav", "aiff", "flac", "ogg" })
    {
        INFO (name);
        const auto format = formatFor (name);
        const auto bytes = agate::testing::encodedAs (*format, silence);
        SampleSource source;
        source.file = temp.folder.getChildFile (juce::String ("silence") + extensionFor (name));
        REQUIRE (source.file.replaceWithData (bytes.getData(), bytes.getSize()));
        const auto reader = makeFileReaderSource()->open (source);
        REQUIRE (reader != nullptr);
        INFO (bytes.getSize() << " bytes");
        CHECK (reader->lengthInFrames == silence.getNumSamples());
    }
}
