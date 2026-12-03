// The load path (../../src/dsp/stream/NOTES.md, Load): every format to float, the first two channels,
// padding, plane E to the bit and plane O as the half-band, regions merged and capped; the store's
// versions, sharing and failures.

#include "StreamHarness.h"

#include "common/dsp/Oversampler2x.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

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
