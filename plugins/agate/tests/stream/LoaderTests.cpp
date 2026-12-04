// The loader pool and the fault-injecting reader (../../src/dsp/stream/NOTES.md, Loader pool, The
// fault-injecting reader): urgency order, one worker per file, the reader cache, seeking per format,
// and every fault mode.

#include "StreamHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <random>

using namespace agate::stream;
using namespace agate::stream::testing;

namespace
{
    LoaderOptions unthreaded (int workers)
    {
        LoaderOptions o;
        o.threaded = false;
        o.workers = workers;
        return o;
    }

    double timeMs (const std::function<void()>& f)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        f();
        return juce::Time::getMillisecondCounterHiRes() - t0;
    }

    std::unique_ptr<FrameReader> openReader (const TestFile& f)
    {
        FaultReaderSource source;
        source.add (f.source.file, f.faults);
        return source.open (f.source);
    }
} // namespace

TEST_CASE ("Loader: the ring closest to empty is served first", "[loader]")
{
    Rig rig (unthreaded (1));
    std::vector<std::shared_ptr<const SampleData>> data;
    for (int i = 0; i < 3; ++i)
    {
        auto& f = rig.add (makeTestFile ("urgent" + juce::String (i), 400000, 1, 40u + (std::uint32_t) i));
        data.push_back (rig.load (f, headPlan (4096)));
    }

    auto& pool = rig.makePool (3);
    auto* slow = rig.port->startStream (pool, *data[0], 0, 1);
    auto* fast = rig.port->startStream (pool, *data[1], 0, 1);
    REQUIRE (slow != nullptr);
    REQUIRE (fast != nullptr);
    rig.loader->serviceUntilIdle();
    REQUIRE (slow->hi.load() - slow->lo.load() == pool.ringFrames());
    REQUIRE (fast->hi.load() - fast->lo.load() == pool.ringFrames());

    // Equal room in both; the slow voice's frames last ten times longer. A new ring has nothing yet.
    slow->rate = 4800.0f;
    fast->rate = 48000.0f;
    SampleView (data[0].get(), slow).keep (slow->lo.load() + 10000, 0);
    SampleView (data[1].get(), fast).keep (fast->lo.load() + 10000, 0);
    auto* fresh = rig.port->startStream (pool, *data[2], 0, 1);
    REQUIRE (fresh != nullptr);

    auto served = [&]
    {
        const auto before = std::array<std::int64_t, 3> { slow->hi.load(), fast->hi.load(), fresh->hi.load() };
        rig.loader->service();
        for (int i = 0; i < 3; ++i)
            if (std::array<StreamRing*, 3> { slow, fast, fresh }[(size_t) i]->hi.load() != before[(size_t) i])
                return i;
        return -1;
    };

    CHECK (served() == 2);
    CHECK (served() == 2);      // its ring still has room for a chunk and the fewest seconds left
    CHECK (served() == 1);
    CHECK (served() == 0);
    CHECK (rig.loader->stats().worstSecondsToEmpty.load() <= (double) (pool.ringFrames() - 10000 - padFrames) / 48000.0);
}

TEST_CASE ("Loader: one worker per file at a time, the others on other files", "[loader]")
{
    Rig rig (unthreaded (4));
    auto& a = rig.add (makeTestFile ("perfileA", 400000, 1, 50u));
    auto& b = rig.add (makeTestFile ("perfileB", 400000, 1, 51u));
    auto da = rig.load (a, headPlan (4096));
    auto db = rig.load (b, headPlan (4096));

    auto& pool = rig.makePool (4);
    std::array<StreamRing*, 4> rings { rig.port->startStream (pool, *da, 0, 1), rig.port->startStream (pool, *da, 50000, 1),
                                       rig.port->startStream (pool, *db, 0, 1), rig.port->startStream (pool, *db, 50000, 1) };
    for (auto* r : rings)
        REQUIRE (r != nullptr);

    const auto before = rig.loader->stats().streamJobs.load();
    rig.loader->service();
    CHECK (rig.loader->stats().streamJobs.load() - before == 2);

    int servedA = 0, servedB = 0;
    for (int i = 0; i < 4; ++i)
        if (rings[(size_t) i]->hi.load() != rings[(size_t) i]->firstFrame.load())
            ++(i < 2 ? servedA : servedB);
    CHECK (servedA == 1);
    CHECK (servedB == 1);

    // The threaded pool: a stalled file holds one worker, and the other files still stream.
    LoaderOptions options;
    options.workers = 2;
    Rig threaded (options);
    auto& stalled = threaded.add (makeTestFile ("stalledfile", 400000, 1, 52u));
    auto& healthy = threaded.add (makeTestFile ("freefile", 400000, 1, 53u));
    auto ds = threaded.load (stalled, headPlan (4096));
    auto df = threaded.load (healthy, headPlan (4096));
    auto& tp = threaded.makePool (6);
    stalled.faults->hold();
    for (int i = 0; i < 3; ++i)
        threaded.port->startStream (tp, *ds, 1000 * i, 1);
    auto* other = threaded.port->startStream (tp, *df, 0, 1);
    REQUIRE (other != nullptr);
    for (int i = 0; i < 3000 && other->hi.load() - other->lo.load() < tp.ringFrames(); ++i)
        sleepMs (1.0);
    CHECK (other->hi.load() - other->lo.load() == tp.ringFrames());
    CHECK (stalled.faults->reads.load() <= 2);      // its load, then the one job that blocked
    stalled.faults->release();
}

TEST_CASE ("Loader: readers are cached per file, reused, capped and closed after their expiry", "[loader]")
{
    auto options = unthreaded (2);
    options.readerExpiryMs = 100.0;
    Rig rig (options);
    auto& f = rig.add (makeTestFile ("cache", 100000, 1, 60u));
    auto data = rig.load (f, headPlan (4096));
    CHECK (f.faults->opens.load() == 1);
    CHECK (fileOf (*data)->cachedReaders() == 1);

    // The load's reader goes back to the cache and the stream takes it.
    auto& pool = rig.makePool (10);
    auto* ring = rig.port->startStream (pool, *data, 0, 1);
    REQUIRE (ring != nullptr);
    rig.loader->service();
    CHECK (f.faults->opens.load() == 1);
    CHECK (fileOf (*data)->cachedReaders() == 0);

    rig.port->stopStream (*ring);
    rig.loader->service();
    CHECK (fileOf (*data)->cachedReaders() == 1);

    // Ten streams hold ten readers; at most eight stay cached when they end.
    std::vector<StreamRing*> rings;
    for (int i = 0; i < 10; ++i)
        rings.push_back (rig.port->startStream (pool, *data, 5000 * i, 1));
    rig.loader->serviceUntilIdle();
    CHECK (f.faults->opens.load() == 10);
    for (auto* r : rings)
    {
        REQUIRE (r != nullptr);
        rig.port->stopStream (*r);
    }
    rig.loader->service();
    CHECK (fileOf (*data)->cachedReaders() == 8);

    // Expiry is checked once a second.
    sleepMs (1100.0);
    rig.loader->service();
    CHECK (fileOf (*data)->cachedReaders() == 0);
}

TEST_CASE ("Loader: every format seeks to the frame", "[loader]")
{
    struct Case
    {
        const char* name;
        int bits;
    };
    const auto c = GENERATE (Case { "wav", 24 }, Case { "aiff", 16 }, Case { "flac", 24 }, Case { "ogg", 16 });
    INFO (c.name);

    std::unique_ptr<juce::AudioFormat> format;
    const juce::String name (c.name);
    if (name == "wav")
        format = std::make_unique<juce::WavAudioFormat>();
    else if (name == "aiff")
        format = std::make_unique<juce::AiffAudioFormat>();
    else if (name == "flac")
        format = std::make_unique<juce::FlacAudioFormat>();
    else
        format = std::make_unique<juce::OggVorbisAudioFormat>();

    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-stream-seek-" + juce::String (juce::Random::getSystemRandom().nextInt64()));
    folder.createDirectory();
    const auto path = folder.getChildFile ("seek." + name);
    const auto bytes = encodeAudio (*format, testSignal (2, 300000, 61u), 48000.0, c.bits, false, 5);
    REQUIRE (path.replaceWithData (bytes.getData(), bytes.getSize()));
    const auto ref = decodeAll (bytes);

    SampleSource source;
    source.file = path;
    auto reader = makeFileReaderSource()->open (source);
    REQUIRE (reader != nullptr);
    REQUIRE (reader->lengthInFrames == ref.getNumSamples());

    std::mt19937 rng (5u);
    std::vector<float> l (4096), r (4096);
    std::array<float*, 2> dest { l.data(), r.data() };
    long bad = 0;
    for (int i = 0; i < 40; ++i)
    {
        const auto start = (std::int64_t) (rng() % (std::uint32_t) (ref.getNumSamples() - 4096));
        REQUIRE (readFrames (*reader, dest.data(), 2, start, 4096));
        for (int k = 0; k < 4096; ++k)
            if (! juce::exactlyEqual (l[(size_t) k], ref.getSample (0, (int) start + k)) || ! juce::exactlyEqual (r[(size_t) k], ref.getSample (1, (int) start + k)))
                ++bad;
    }
    folder.deleteRecursively();
    CHECK (bad == 0);
}

TEST_CASE ("Fault reader: delay, jitter, stall, hold, short reads, failure and the instant reader", "[fault][paced]")
{
    auto f = makeTestFile ("faults", 100000, 2, 70u);
    auto reader = openReader (f);
    REQUIRE (reader != nullptr);
    std::vector<float> l (2000), r (2000);
    std::array<float*, 2> dest { l.data(), r.data() };

    SECTION ("instant")
    {
        int got = 0;
        CHECK (timeMs ([&] { got = reader->read (dest.data(), 2, 0, 2000); }) < 20.0);
        CHECK (got == 2000);
        CHECK (juce::exactlyEqual (l[1999], f.reference.getSample (0, 1999)));
    }

    SECTION ("delay and jitter")
    {
        f.faults->delayMs = 15.0;
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 0, 100); }) >= 15.0);

        f.faults->delayMs = 0.0;
        f.faults->jitterMs = 10.0;
        double low = 1.0e9, high = 0.0;
        for (int i = 0; i < 30; ++i)
        {
            const auto t = timeMs ([&] { reader->read (dest.data(), 2, 0, 100); });
            low = std::min (low, t);
            high = std::max (high, t);
        }
        CHECK (high - low > 2.0);
        CHECK (high < 30.0);
    }

    SECTION ("stall from a frame, once, for a time")
    {
        f.faults->stallFrom = 50000;
        f.faults->stallMs = 150.0;
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 0, 2000); }) < 20.0);
        CHECK_FALSE (f.faults->stallStarted());
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 49000, 2000); }) >= 140.0);
        CHECK (f.faults->stallStarted());
        CHECK (f.faults->stalledReads.load() == 1);
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 60000, 2000); }) < 20.0);
    }

    SECTION ("stall until released, and hold")
    {
        f.faults->stallFrom = 0;
        std::thread releaser ([&] { sleepMs (80.0); f.faults->release(); });
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 0, 100); }) >= 70.0);
        releaser.join();

        f.faults->hold();
        std::thread unhold ([&] { sleepMs (60.0); f.faults->release(); });
        CHECK (timeMs ([&] { reader->read (dest.data(), 2, 0, 100); }) >= 50.0);
        unhold.join();
    }

    SECTION ("short reads: the caller reads again and gets every frame")
    {
        f.faults->shortFraction = 0.07;
        CHECK (reader->read (dest.data(), 2, 0, 2000) == 140);
        const auto before = f.faults->reads.load();
        REQUIRE (readFrames (*reader, dest.data(), 2, 30000, 2000));
        CHECK (f.faults->reads.load() - before >= 14);
        for (int k = 0; k < 2000; ++k)
            REQUIRE (juce::exactlyEqual (r[(size_t) k], f.reference.getSample (1, 30000 + k)));
    }

    SECTION ("failure from a frame")
    {
        f.faults->failFrom = 10000;
        CHECK (reader->read (dest.data(), 2, 0, 2000) == 2000);
        CHECK (reader->read (dest.data(), 2, 9000, 2000) == -1);
        CHECK_FALSE (readFrames (*reader, dest.data(), 2, 9500, 1000));
        CHECK (f.faults->failedReads.load() == 2);
    }

    SECTION ("frames outside the file read as zeros without touching the reader")
    {
        const auto before = f.faults->reads.load();
        REQUIRE (readFrames (*reader, dest.data(), 2, 100000 + 50, 500));
        REQUIRE (readFrames (*reader, dest.data(), 2, -3000, 600));
        CHECK (f.faults->reads.load() == before);
        CHECK (std::all_of (l.begin(), l.begin() + 600, [] (float v) { return juce::exactlyEqual (v, 0.0f); }));

        REQUIRE (readFrames (*reader, dest.data(), 2, 99900, 200));
        CHECK (juce::exactlyEqual (l[99], f.reference.getSample (0, 99999)));
        CHECK (juce::exactlyEqual (l[100], 0.0f));
    }
}

TEST_CASE ("Fault reader: a stream whose file fails is marked failed and its loader moves on", "[fault][loader]")
{
    Rig rig (unthreaded (2));
    auto& f = rig.add (makeTestFile ("failing", 200000, 1, 80u));
    auto& g = rig.add (makeTestFile ("healthy", 200000, 1, 81u));
    auto df = rig.load (f, headPlan (4096));
    auto dg = rig.load (g, headPlan (4096));
    f.faults->failFrom = 40000;

    auto& pool = rig.makePool (2);
    auto* bad = rig.port->startStream (pool, *df, 0, 1);
    auto* good = rig.port->startStream (pool, *dg, 0, 1);
    REQUIRE (bad != nullptr);
    REQUIRE (good != nullptr);
    SampleView badView (df.get(), bad), goodView (dg.get(), good);

    for (int i = 0; i < 40; ++i)
    {
        rig.loader->serviceUntilIdle();
        badView.keep (bad->hi.load() - 1000, 0);
        goodView.keep (good->hi.load() - 1000, 0);
    }

    CHECK (bad->failed());
    CHECK (badView.streamFailed());
    CHECK (bad->hi.load() <= 40000);
    CHECK_FALSE (good->failed());
    CHECK (good->hi.load() == 200000 + padFrames);
    CHECK (rig.loader->stats().readFailures.load() == 1);

    // The failure belongs to that stream: the same ring restarted on a healthy part streams again.
    rig.port->restartStream (*bad, 0, 1);
    CHECK_FALSE (bad->failed());
    rig.loader->serviceUntilIdle();
    CHECK (bad->hi.load() > 4096);
}
