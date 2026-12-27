// Blocks through the processor (src/dsp/blocks/NOTES.md, Scan, edits, session): a scan under a host's transport, where
// its blocks lie, what plays afterwards, the edits and their undo steps, the session on any thread. The editor is closed.

#include "detector/Signals.h"
#include "support/ProcessorHelpers.h"

#include "common/plugin/AbCompare.h"
#include "common/testing/ScratchSession.h"
#include "common/testing/SessionChecks.h"
#include "plugin/SongState.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>

using namespace halite;
using namespace halite::testing;
using namespace halite::dsp::blocks;

namespace
{
    struct Transport final : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setTimeInSamples (position);
            info.setIsPlaying (playing);
            return info;
        }
        std::int64_t position = 0;
        bool playing = false;
    };

    const std::vector<int> oddBlocks { 512, 37, 480, 1, 1024, 333 };

    /** A singer: a vowel, and noise bursts of different levels as esses at `places` (seconds, 110 ms each). */
    Samples voice (double seconds, double rate, const std::vector<double>& places, unsigned seed = 3)
    {
        const auto n = samplesFor (seconds, rate);
        auto x = harmonic ({ .f0 = 160.0, .topHz = 0.45 * rate, .tiltDbPerOctave = -9.0, .rms = 0.1, .seed = seed }, n, rate);
        const auto length = samplesFor (0.11, rate);
        for (size_t k = 0; k < places.size(); ++k)
        {
            const auto from = samplesFor (places[k], rate);
            const auto burst = gated (bandNoise (4500.0, 12000.0, length, rate, seed + 10 + (unsigned) k, 0.03 + 0.02 * (double) (k % 4)), 0, length, rate);
            for (int i = 0; i < length && from + i < n; ++i)
                x[(size_t) (from + i)] += burst[(size_t) i];
        }
        return x;
    }

    const std::vector<double> song { 0.6, 1.3, 2.0, 2.7, 3.4, 4.1, 4.8 };
    constexpr double songSeconds = 5.5;

    /** A host with the song on a track, its editor closed. The message thread gets its turn every 50 ms of audio. */
    struct Host
    {
        explicit Host (double r = 48000.0, LatencyMode mode = LatencyMode::normal, std::vector<int> sizes = { 512 }) : rate (r), blocks (std::move (sizes))
        {
            p.setPlayHead (&transport);
            p.setLatencyMode (mode);
            p.prepareToPlay (rate, 2048);
        }
        ~Host() { p.setPlayHead (nullptr); }

        /** Plays [from, to) of the track, whose first sample lies at song position `origin`; what comes out. */
        juce::AudioBuffer<float> play (const Samples& track, double from, double to, std::int64_t origin = 0)
        {
            const auto first = samplesFor (from, rate), last = std::min (samplesFor (to, rate), (int) track.size());
            return process (last - first, true, origin + first, [&] (int i) { return track[(size_t) (first + i)]; });
        }
        void stop (double seconds = 0.5)
        {
            process (samplesFor (seconds, rate), false, transport.position, [] (int) { return 0.0f; });
        }

        template <typename Source>
        juce::AudioBuffer<float> process (int n, bool playing, std::int64_t position, Source&& source)
        {
            juce::AudioBuffer<float> out (2, n);
            juce::MidiBuffer midi;
            transport.playing = playing;
            for (int at = 0; at < n;)
            {
                const auto size = std::min (blocks[next++ % blocks.size()], n - at);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < size; ++i)
                        out.setSample (ch, at + i, source (at + i));
                transport.position = playing ? position + at : position;
                juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), 2, at, size);
                p.processBlock (block, midi);
                at += size;
                sinceService += size;
                if (serviced && sinceService >= samplesFor (0.05, rate))
                {
                    sinceService = 0;
                    p.getScan().service();
                }
            }
            if (playing)
                transport.position = position + n;
            return out;
        }

        void scan (const Samples& track, double from, double to, std::int64_t origin = 0)
        {
            p.getScan().start();
            play (track, from, to, origin);
            stop();
        }

        ScanControl& control() { return p.getScan(); }
        const Song& known() { return p.getScan().song(); }
        std::vector<std::uint32_t> ids()
        {
            std::vector<std::uint32_t> all;
            for (const auto& b : known().blocks)
                all.push_back (b.id);
            return all;
        }

        HaliteProcessor p;
        Transport transport;
        const double rate;
        const std::vector<int> blocks;
        size_t next = 0;
        int sinceService = 0;
        bool serviced = true;
    };

    std::array<std::uint32_t, 1> one (std::uint32_t id) { return { id }; }

    /** What the finder says of the detector's own hops, without chain, feed or clocks. */
    std::vector<Block> foundOffline (const Samples& x, double rate, const dsp::DetectorSettings& s)
    {
        const auto r = probeChannels ({ &x, &x }, rate, s);
        Recording rec;
        rec.sampleRate = rate;
        rec.samplesPerRecord = r.hopSize;
        for (const auto& h : r.hops)
        {
            rec.sibilanceDb.push_back (h.reductions[0].sibilanceDb);
            rec.inputPeak.push_back (0.1f);
        }
        return findBlocks (rec, s.detection).blocks;
    }

    /** Other words, with esses in the same places. */
    Samples otherTake (double rate)
    {
        auto take = voice (songSeconds, rate, song, 77);
        myzel::testing::PortableRandom rng (5);
        const auto syllable = samplesFor (0.07, rate);
        for (int from = 0; from < (int) take.size(); from += syllable)
        {
            const auto gain = rng.uniformFloat (0.05f, 1.5f);
            for (int i = from; i < std::min ((int) take.size(), from + syllable); ++i)
                take[(size_t) i] *= gain;
        }
        return take;
    }

    juce::AudioBuffer<float> renderFresh (const juce::MemoryBlock& session, const Samples& track, double rate, bool otherThread)
    {
        Host h (rate);
        h.serviced = false;     // an offline render: no message loop, no timer
        if (otherThread)
            std::thread ([&] { restore (h.p, session); h.p.prepareToPlay (rate, 2048); }).join();
        else
            restore (h.p, session);
        return h.play (track, 0.0, songSeconds);
    }
}

TEST_CASE ("Scan: blocks lie where the esses are, at any rate, latency and block size", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto mode : { LatencyMode::normal, LatencyMode::live })
        {
            const auto track = voice (songSeconds, rate, song);
            Host h (rate, mode, oddBlocks);
            const auto origin = (std::int64_t) samplesFor (61.0, rate) + 17;
            h.scan (track, 0.0, songSeconds, origin);
            INFO ("rate " << rate << ", latency mode " << (int) mode);

            REQUIRE (h.control().state() == ScanState::ready);
            REQUIRE (h.known().stretches.size() == 1);
            CHECK (h.known().stretches[0].start() == Catch::Approx ((double) origin / rate).margin (0.006));
            CHECK (h.known().stretches[0].end() == Catch::Approx ((double) origin / rate + songSeconds).margin (0.012));
            REQUIRE (h.known().blocks.size() == song.size());

            auto settings = h.p.readSettings().detector;
            const auto offline = foundOffline (track, rate, settings);
            REQUIRE (offline.size() == song.size());
            const auto record = h.p.getChain().feed().recordSamples() / rate;
            const auto pad = 0.001 * FinderTuning{}.padStartMs;
            std::vector<double> starts;
            for (size_t k = 0; k < song.size(); ++k)
            {
                const auto& b = h.known().blocks[k];
                const auto start = b.start - (double) origin / rate, end = b.end - (double) origin / rate;
                INFO ("ess " << k << " at " << song[k] << " s: block " << start << " to " << end << ", the detector alone " << offline[k].start << " to " << offline[k].end);
                CHECK (start + pad > song[k]);
                CHECK (start + pad < song[k] + 0.013);
                CHECK (std::abs (end - offline[k].end) <= record);
                CHECK (std::abs (b.levelDb - offline[k].levelDb) < 0.6f);
                starts.push_back (std::abs (start - offline[k].start));
            }
            // S at an onset hangs on the noise cue's grid, another one offline: a dip there may move a single start.
            std::sort (starts.begin(), starts.end());
            CHECK (starts[starts.size() / 2] <= record);
        }
}

TEST_CASE ("Scan: a click is in the column it was sung in", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto mode : { LatencyMode::normal, LatencyMode::live })
        {
            Host h (rate, mode, oddBlocks);
            h.p.prepareToPlay (rate, 2048);
            const auto origin = (std::int64_t) samplesFor (600.0, rate) + 1234;
            Samples track ((size_t) samplesFor (3.0, rate), 0.0f);
            std::vector<std::int64_t> clicked;
            for (int k = 0; k < 9; ++k)
            {
                const auto column = (std::int64_t) (600.0 / columnSeconds) + 40 + 61 * k;
                clicked.push_back (column);
                track[(size_t) (std::llround (((double) column + 0.5) * columnSeconds * rate) - origin)] = 0.9f;
            }
            h.scan (track, 0.0, 3.0, origin);

            std::vector<std::int64_t> heard;
            REQUIRE (h.known().stretches.size() == 1);
            const auto& s = h.known().stretches[0];
            for (size_t c = 0; c < s.columns.size(); ++c)
                if (toDb (s.columns[c].peak) > -20.0f)
                    heard.push_back (s.firstColumn + (std::int64_t) c);
            INFO ("rate " << rate << ", latency mode " << (int) mode);
            CHECK ((heard == clicked));
        }
}

TEST_CASE ("Scan: waits for the transport, shows blocks as they come, ends with it", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();

    // What played before the press is not in it.
    h.play (track, 0.0, 1.0);
    h.stop();
    CHECK (h.known().empty());
    c.start();
    CHECK (c.state() == ScanState::armed);
    h.stop (1.0);
    CHECK (c.state() == ScanState::armed);
    CHECK (h.known().empty());

    const auto before = c.revision();
    h.play (track, 0.0, 3.2);
    CHECK (c.state() == ScanState::scanning);
    CHECK (c.revision() != before);
    CHECK (h.known().blocks.size() >= 3);
    CHECK (c.secondsScanned() == Catch::Approx (3.2).margin (0.1));
    CHECK (c.playhead().playing);
    CHECK (c.playhead().seconds == Catch::Approx (3.2).margin (0.02));
    CHECK_FALSE (h.p.getUndoManager().canUndo());

    h.stop();
    CHECK (c.state() == ScanState::ready);
    CHECK_FALSE (c.playhead().playing);
    CHECK (c.playhead().seconds == Catch::Approx (3.2).margin (0.001));
    CHECK (h.known().blocks.size() == 4);
    CHECK (c.report().found == 4);
    CHECK (h.p.getUndoManager().getUndoDescription() == "Scan");
    CHECK (h.p.getUndoManager().canUndo());

    // Playing on after it adds nothing; a locate's short gap does not end a scan.
    const auto known = h.known();
    h.play (track, 3.2, songSeconds);
    CHECK ((h.known() == known));
    c.start();
    h.play (track, 3.0, 4.0);
    h.stop (0.05);
    h.play (track, 4.0, songSeconds);
    CHECK (c.state() == ScanState::scanning);
    h.stop();
    CHECK (h.known().blocks.size() == song.size());
}

TEST_CASE ("Scan: blocks come while it scans, noise over the finder's floor or not", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    std::vector<double> places;
    for (auto t = 0.6; t < 19.0; t += 0.7)
        places.push_back (t);
    auto track = voice (20.0, rate, places);
    const auto hiss = bandNoise (100.0, 20000.0, (int) track.size(), rate, 9, 0.0016);
    for (size_t i = 0; i < track.size(); ++i)
        track[i] += hiss[i];

    Host h;
    setParam (h.p, params::detection, 1.0f);
    h.control().start();
    h.play (track, 0.0, 12.0);
    CHECK (h.known().blocks.size() >= 8);
    h.play (track, 12.0, 20.0);
    h.stop();
    // Cut into pieces, and still a block for every ess.
    CHECK (h.known().stretches.size() == 1);
    REQUIRE (h.known().blocks.size() == places.size());
    for (size_t k = 0; k < places.size(); ++k)
    {
        INFO ("ess at " << places[k] << ", block " << h.known().blocks[k].start << " to " << h.known().blocks[k].end);
        CHECK (h.known().blocks[k].start == Catch::Approx (places[k]).margin (0.03));
        CHECK (h.known().blocks[k].end == Catch::Approx (places[k] + 0.11).margin (0.04));
    }
}

TEST_CASE ("Scan: a host that stops calling ends it too, and a second press at once", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    h.control().start();
    h.play (track, 0.0, 4.6);
    for (int i = 0; i < 20; ++i)
        h.control().service();
    CHECK (h.control().state() == ScanState::scanning);
    for (int i = 0; i < 20; ++i)
        h.control().service();
    CHECK (h.control().state() == ScanState::ready);
    CHECK (h.known().blocks.size() == 6);

    // In the middle of the ess at 1.3 s: the half that was heard.
    Host cut;
    cut.control().start();
    cut.play (track, 0.0, 1.35);
    cut.control().stop();
    CHECK (cut.control().state() == ScanState::ready);
    REQUIRE (cut.known().blocks.size() == 2);
    CHECK (cut.known().blocks[1].end == Catch::Approx (1.35).margin (0.02));

    // Pressed and pressed again with nothing played: nothing, not even an undo step.
    Host idle;
    idle.control().start();
    idle.control().stop();
    CHECK (idle.known().empty());
    CHECK_FALSE (idle.p.getUndoManager().canUndo());
}

TEST_CASE ("Scan: an ess cut off by the stop is made whole by the next scan", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host whole;
    whole.scan (track, 0.0, songSeconds);
    Host h;
    h.scan (track, 0.0, 2.05);
    REQUIRE (h.known().blocks.size() == 3);
    const auto id = h.known().blocks[2].id;
    h.scan (track, 1.5, songSeconds);
    REQUIRE (h.known().blocks.size() == song.size());
    CHECK (h.known().blocks[2].id == id);
    for (size_t k = 0; k < song.size(); ++k)
    {
        CHECK (h.known().blocks[k].start == Catch::Approx (whole.known().blocks[k].start).margin (0.0015));
        CHECK (h.known().blocks[k].end == Catch::Approx (whole.known().blocks[k].end).margin (0.0015));
    }
    CHECK (h.known().stretches.size() == 1);

    // A stop in a known ess leaves the ess as it was known.
    const auto before = h.known().blocks;
    h.scan (track, 2.4, 2.75);
    CHECK ((h.known().blocks[3] == before[3]));
}

TEST_CASE ("Scan: a loop scans the same place again and again, harmlessly", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h (48000.0, LatencyMode::normal, oddBlocks);
    h.control().start();
    h.play (track, 1.0, 3.0);
    h.control().service();
    const auto third = [&] { return std::as_const (h.known()).blocks.back().id; };
    for (int i = 0; i < 4; ++i)
        h.play (track, 1.0, 3.0);
    // An edit on what this scan has found, and two more rounds.
    h.control().setTrim (one (third()), -3.0f);
    h.play (track, 1.0, 3.0);
    h.play (track, 1.0, 3.0);
    h.stop();
    REQUIRE (h.known().blocks.size() == 3);
    CHECK (h.known().stretches.size() == 1);
    CHECK (h.known().blocks.back().trimDb == Catch::Approx (-3.0f));
    CHECK (h.control().secondsScanned() == Catch::Approx (14.0).margin (0.2));
}

TEST_CASE ("Scan: a new sample rate, and a reader the ring has overtaken, leave no wrong place", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    const auto isRight = [&] (Host& h)
    {
        for (const auto& b : h.known().blocks)
        {
            const auto t = std::fmod (b.start + 0.001 * FinderTuning{}.padStartMs, songSeconds);
            INFO ("block at " << b.start);
            CHECK (std::any_of (song.begin(), song.end(), [t] (double e) { return t > e && t < e + 0.013; }));
        }
    };

    Host h;
    h.control().start();
    h.play (track, 0.0, 3.2);
    h.p.prepareToPlay (44100.0, 2048);
    h.control().service();
    CHECK (h.known().blocks.size() == 4);
    CHECK (h.control().isActive());
    h.stop();
    CHECK_FALSE (h.control().isActive());
    isRight (h);

    // 110 s without the message thread's turn, as in an offline render: the ring holds the last 84.
    Host late;
    late.control().start();
    late.play (track, 0.0, songSeconds);
    late.serviced = false;
    for (int i = 1; i <= 20; ++i)
        late.play (track, 0.0, songSeconds, (std::int64_t) i * (std::int64_t) track.size());
    late.serviced = true;
    late.stop();
    REQUIRE (late.known().stretches.size() == 2);
    CHECK (late.known().stretches[0].start() == Catch::Approx (0.0).margin (0.006));
    CHECK (late.known().stretches[1].end() == Catch::Approx (21.0 * songSeconds).margin (0.012));
    CHECK (late.known().blocks.size() > 100);
    isRight (late);

    // A loop shorter than the reader's turn writes more of the transport log than it keeps.
    Host loops;
    loops.control().start();
    loops.play (track, 0.0, songSeconds);
    loops.serviced = false;
    for (int i = 0; i < 400; ++i)
        loops.play (track, 0.5, 0.52);
    loops.serviced = true;
    loops.play (track, 0.0, 2.5);
    loops.stop();
    CHECK (loops.known().blocks.size() == song.size());
    CHECK (loops.known().stretches.size() == 1);
    isRight (loops);
}

TEST_CASE ("Scan: afterwards the output is the blocks' gains", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    const auto track = voice (songSeconds, rate, song);
    Host h (rate, LatencyMode::normal, oddBlocks);
    setParam (h.p, params::range, 12.0f);
    h.scan (track, 0.0, songSeconds);
    REQUIRE (h.known().blocks.size() == song.size());
    h.control().setOn (true);
    h.control().setTrim (one (h.ids()[1]), -4.0f);
    h.control().setOff (one (h.ids()[2]), true);

    const auto out = h.play (track, 0.0, songSeconds);
    const auto s = h.p.readSettings();
    const auto latency = h.p.getLatencySamples();
    auto worstInside = 0.0, worstOutside = 0.0;
    auto cuts = 0;
    for (int i = latency; i < out.getNumSamples(); ++i)
    {
        const auto t = (i - latency) / rate;
        const auto x = (double) track[(size_t) (i - latency)];
        auto near = false;
        for (const auto& b : h.known().blocks)
        {
            near = near || (t > b.start - 0.008 && t < b.end + 0.008);
            if (t > b.start + 0.008 && t < b.end - 0.008)
            {
                const auto cut = cutDb (b, s.detector.thresholdDb, s.detector.rangeDb);
                cuts += cut > 1.0f ? 1 : 0;
                worstInside = std::max (worstInside, std::abs (out.getSample (0, i) - x * std::pow (10.0, -cut / 20.0)));
            }
        }
        if (! near)
            worstOutside = std::max (worstOutside, std::abs (out.getSample (0, i) - x));
    }
    INFO ("inside " << worstInside << ", outside " << worstOutside);
    CHECK (cuts > samplesFor (0.4, rate));
    CHECK (worstInside < 1.0e-5);
    CHECK (worstOutside < 1.0e-7);
}

TEST_CASE ("Scan: a session plays its blocks at once, restored on any thread, to the bit", "[processor][scan][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    const auto track = voice (songSeconds, rate, song);
    Host h (rate);
    h.scan (track, 0.0, songSeconds);
    const auto ids = h.ids();
    h.control().setOn (true);
    h.control().setShape (Shape::split);
    h.control().setTrim (one (ids[0]), -6.0f);
    h.control().setOff (one (ids[1]), true);
    REQUIRE (h.control().setEdges (ids[2], 1.98, 2.2));
    const auto drawn = h.control().add (0.2, 0.33);
    REQUIRE (drawn != 0);
    h.control().setTrim (one (drawn), -5.0f);

    const auto saved = stateOf (h.p);
    const auto played = renderFresh (saved, track, rate, false);
    CHECK (identical (renderFresh (saved, track, rate, true), played));

    Host same (rate);
    restore (same.p, saved);
    CHECK ((same.known() == h.known()));
    CHECK (same.control().isOn());
    CHECK (same.control().shape() == Shape::split);
    CHECK_FALSE (same.control().needsScan());
    CHECK (stateOf (same.p) == saved);
    CHECK_FALSE (same.p.getUndoManager().canUndo());

    // The first instance, its transport started afresh, plays the same.
    h.p.reset();
    CHECK (identical (h.play (track, 0.0, songSeconds), played));

    // Auto sounds different, so the blocks were heard.
    h.control().setOn (false);
    h.p.reset();
    CHECK_FALSE (identical (h.play (track, 0.0, songSeconds), played));
}

TEST_CASE ("Scan: a restore on another thread holds at once and replaces everything", "[processor][scan][state][restore]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("HaliteScanTests");
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    const auto untouched = stateOf (h.p);
    h.scan (track, 0.0, songSeconds);
    h.control().setOn (true);
    h.control().setTrim (one (h.ids()[0]), -2.0f);
    const auto session = stateOf (h.p);

    Host other;
    other.scan (track, 0.0, 2.0);
    other.control().start();
    other.play (track, 2.0, 4.0);
    REQUIRE (other.control().isActive());
    CHECK ((myzel::testing::restoreElsewhere (other.p, session) == session));
    CHECK (other.control().isOn());

    // An undo step or an edit of the old song made before the message arrives is lost to it.
    other.p.getUndoManager().undo();
    CHECK ((other.known() == h.known()));
    CHECK_FALSE (other.control().isActive());
    CHECK (stateOf (other.p) == session);
    other.control().setTrim (one (other.ids()[0]), -7.0f);
    CHECK (stateOf (other.p) != session);

    // A session from before Blocks, or one that never used it: Auto, and nothing scanned.
    myzel::testing::restoreElsewhere (other.p, untouched);
    other.control().service();
    CHECK (other.known().empty());
    CHECK_FALSE (other.control().isOn());
    CHECK (stateOf (other.p) == untouched);
}

TEST_CASE ("Scan: hosts saving and restoring while blocks are edited get whole sessions", "[processor][scan][state][session]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("HaliteScanTests");
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    h.scan (track, 0.0, songSeconds);
    const auto session = stateOf (h.p);

    std::atomic<bool> running { true };
    std::atomic<int> saves { 0 }, bad { 0 };
    std::thread host ([&]
    {
        for (int i = 0; running.load(); ++i)
        {
            if (i % 5 == 0)
                restore (h.p, session);
            juce::MemoryBlock m;
            h.p.getStateInformation (m);
            const auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
            const auto read = songState::read (juce::ValueTree::fromXml (*xml).getChildWithName (sessionKeys::song));
            if (read.stretches.size() != 1 || read.blocks.size() < song.size())
                ++bad;
            ++saves;
        }
    });
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (1500);
    for (int i = 0; std::chrono::steady_clock::now() < until; ++i)
    {
        const auto ids = h.ids();
        h.control().setTrim (one (ids[(size_t) i % ids.size()]), (float) (i % 20) - 10.0f);
        if (i % 7 == 0)
            h.p.getUndoManager().undo();
        if (i % 50 == 0)
            h.play (track, 0.0, 0.1);
        h.control().service();
    }
    running = false;
    host.join();
    INFO ("saves " << saves.load());
    CHECK (saves.load() > 20);
    CHECK (bad.load() == 0);
    h.control().service();
    CHECK (h.known().blocks.size() == song.size());
}

TEST_CASE ("Scan: every edit is one undo step, a scan too", "[processor][scan][undo]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    auto& undo = h.p.getUndoManager();
    h.scan (track, 0.0, songSeconds);

    std::vector<Song> states { Song {}, h.known() };
    const auto did = [&] (const char* name)
    {
        INFO (name);
        CHECK (undo.getUndoDescription() == name);
        states.push_back (h.known());
    };

    const auto ids = h.ids();
    c.beginEdit ("Trim blocks");
    for (int i = 1; i <= 10; ++i)
        c.moveTrim (ids, -0.3f * (float) i);
    c.endEdit();
    CHECK (h.known().blocks[4].trimDb == Catch::Approx (-3.0f));
    did ("Trim blocks");
    c.setOff (std::span (ids).first (2), true);
    did ("Block off");
    REQUIRE (c.setEdges (ids[3], 2.6, 2.9));
    did ("Block edges");
    const auto drawn = c.add (0.1, 0.2);
    did ("Add block");
    c.setTrim (one (drawn), 2.0f);
    did ("Trim");
    c.remove (std::vector { drawn, ids[5] });
    CHECK (h.known().blocks.size() == song.size());
    did ("Remove block");
    c.reset (ids);
    for (const auto& b : h.known().blocks)
        CHECK_FALSE (b.touched());
    did ("Reset block");

    // Beside a parameter's own step.
    auto* threshold = h.p.getState().getParameter (params::threshold);
    undo.beginNewTransaction ("Threshold");
    threshold->beginChangeGesture();
    threshold->setValueNotifyingHost (0.25f);
    threshold->endChangeGesture();
    c.clearAll();
    CHECK (h.known().empty());
    undo.undo();
    CHECK ((h.known().blocks == states.back().blocks));
    CHECK (threshold->getValue() == Catch::Approx (0.25f).margin (0.01));
    undo.undo();
    CHECK (threshold->getValue() != Catch::Approx (0.25f).margin (0.01));

    for (int round = 0; round < 2; ++round)
    {
        for (auto i = states.size() - 1; i > 0; --i)
        {
            INFO ("step " << i);
            CHECK ((h.known().blocks == states[i].blocks));
            CHECK ((h.known().stretches == states[i].stretches));
            REQUIRE (undo.undo());
        }
        CHECK (h.known().empty());
        for (size_t i = 1; i < states.size(); ++i)
        {
            REQUIRE (undo.redo());
            CHECK ((h.known().blocks == states[i].blocks));
        }
    }

    // A gesture that ends where it began, one given up, one about nothing: no steps.
    const auto name = undo.getUndoDescription();
    c.beginEdit ("Nothing");
    c.moveTrim (ids, 5.0f);
    c.moveTrim (ids, 0.0f);
    c.endEdit();
    c.beginEdit ("Given up");
    c.moveTrim (ids, 5.0f);
    REQUIRE (c.setEdges (ids[3], 2.5, 3.0));
    c.cancelEdit();
    c.setOff (one (4711), true);
    CHECK ((h.known().blocks == states.back().blocks));
    CHECK (undo.getUndoDescription() == name);
}

TEST_CASE ("Scan: edits and undo during a scan are kept apart from it", "[processor][scan][undo]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    auto& undo = h.p.getUndoManager();
    h.scan (track, 0.0, 2.5);
    const auto old = h.ids();
    REQUIRE (old.size() == 3);

    c.start();
    h.play (track, 0.0, 4.0);
    const auto fresh = h.known().blocks.back().id;
    c.setTrim (one (old[0]), -2.0f);
    c.setTrim (one (fresh), -3.0f);
    undo.undo();        // the last one, while it scans
    CHECK (find (h.known(), fresh)->trimDb == Catch::Approx (0.0f));
    undo.redo();
    CHECK (c.state() == ScanState::scanning);
    h.play (track, 4.0, songSeconds);
    h.stop();
    REQUIRE (h.known().blocks.size() == song.size());
    CHECK (find (h.known(), old[0])->trimDb == Catch::Approx (-2.0f));
    CHECK (find (h.known(), fresh)->trimDb == Catch::Approx (-3.0f));

    // The scan goes, the edit of the old block stays, and then goes too.
    undo.undo();
    CHECK (h.ids() == old);
    CHECK (find (h.known(), old[0])->trimDb == Catch::Approx (-2.0f));
    undo.undo();
    CHECK (find (h.known(), old[0])->trimDb == Catch::Approx (-2.0f));
    undo.undo();
    CHECK (find (h.known(), old[0])->trimDb == Catch::Approx (0.0f));
    CHECK (h.known().blocks.size() == 3);

    // An older scan undone under a running one ends that one.
    c.start();
    h.play (track, 0.0, 2.5);
    undo.undo();
    CHECK_FALSE (c.isActive());
    CHECK (h.known().empty());
}

TEST_CASE ("Scan: a new scan keeps the edits on the same take and drops them on another", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    const auto track = voice (songSeconds, rate, song);
    const auto take = otherTake (rate);

    for (const auto same : { true, false })
    {
        Host h;
        h.scan (track, 0.0, songSeconds);
        const auto ids = h.ids();
        h.control().setTrim (one (ids[2]), -4.0f);
        h.control().setOff (one (ids[4]), true);
        h.scan (same ? scaled (track, 0.4) : take, 0.0, songSeconds);
        CHECK (h.control().report().kept == (same ? 2 : 0));
        CHECK (h.control().report().lost == (same ? 0 : 2));
        h.p.getUndoManager().undo();
        CHECK (find (h.known(), ids[2])->trimDb == Catch::Approx (-4.0f));
    }
}

TEST_CASE ("Scan: asks for a new one when what it depends on has changed", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    CHECK_FALSE (h.control().needsScan());
    h.scan (track, 0.0, songSeconds);
    CHECK_FALSE (h.control().needsScan());
    setParam (h.p, params::threshold, -20.0f);
    setParam (h.p, params::range, 3.0f);
    setParam (h.p, params::lookahead, 2.0f);
    CHECK_FALSE (h.control().needsScan());
    setParam (h.p, params::detectLow, 3000.0f);
    CHECK (h.control().needsScan());
    h.scan (track, 0.0, 3.0);
    CHECK (h.control().needsScan());        // the rest
    h.scan (track, 2.5, songSeconds);
    CHECK_FALSE (h.control().needsScan());
    setParam (h.p, params::detection, 1.0f);
    CHECK (h.control().needsScan());
}

TEST_CASE ("Scan: a place that plays other audio is marked until it is right again", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    const auto track = voice (songSeconds, rate, song);
    Host h;
    h.scan (track, 0.0, songSeconds);
    h.control().setOn (true);
    h.play (track, 0.0, songSeconds);
    h.stop();
    CHECK (h.control().changedPlaces().empty());

    const auto other = otherTake (rate);
    h.play (track, 0.0, 1.5);
    h.play (other, 1.5, 4.0);
    h.stop();
    juce::String places;
    for (const auto& c : h.control().changedPlaces())
        places << juce::String (c.start, 3) << " to " << juce::String (c.end, 3) << "  ";
    INFO ("marked: " << places);
    REQUIRE (h.control().changedPlaces().size() == 1);
    CHECK (h.control().changedPlaces()[0].start > 1.5);
    CHECK (h.control().changedPlaces()[0].end == Catch::Approx (4.0).margin (0.2));
    h.play (track, 0.0, songSeconds);
    h.stop();
    CHECK (h.control().changedPlaces().empty());
}

TEST_CASE ("Scan: a new scan of changed audio takes its marks off, for good", "[processor][scan]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto rate = 48000.0;
    const auto track = voice (songSeconds, rate, song), other = otherTake (rate);
    for (const auto size : { 512, 2048 })
        for (const auto looped : { false, true })
        {
            INFO ("blocks of " << size << ", looped " << looped);
            Host h (rate, LatencyMode::normal, { size });
            auto& c = h.control();
            h.scan (track, 0.0, songSeconds);
            c.setOn (true);
            h.play (other, 1.0, songSeconds);
            h.stop();
            REQUIRE (c.changedPlaces().size() == 1);

            // While it scans, what it has merged stays unmarked: the player speaks of the old scan until it has the new plan.
            c.start();
            for (int pass = 0; pass < (looped ? 3 : 1); ++pass)
            {
                h.play (other, 1.0, 3.5);
                const auto merged = h.known().stretches.size() == 1 ? 2.0 : 0.0;
                for (const auto& place : c.changedPlaces())
                    CHECK (place.start > merged);
            }
            h.play (other, 3.5, songSeconds);
            c.stop();
            CHECK (c.changedPlaces().empty());

            // Its first half second too, in which the detector settled: that was other audio, not a better scan of this one.
            h.stop();
            h.play (other, 1.0, songSeconds);
            h.stop();
            CHECK (c.changedPlaces().empty());
        }
}

TEST_CASE ("Scan: only Logic's family gets the AU's extra notice", "[processor][scan][state]")
{
    using P = juce::AudioProcessor;
    using H = juce::PluginHostType;
    const auto told = [] (P::WrapperType wrapper, H::HostType host)
    {
        const auto d = HaliteProcessor::unsavedChange (wrapper, host);
        CHECK (d.nonParameterStateChanged);
        CHECK (d.programChanged == d.latencyChanged);
        CHECK (d.programChanged == d.parameterInfoChanged);
        return d.programChanged;
    };

    for (const auto host : { H::AppleLogic, H::AppleGarageBand, H::AppleMainStage })
    {
        CHECK (told (P::wrapperType_AudioUnit, host));
        CHECK_FALSE (told (P::wrapperType_VST3, host));
    }

    for (const auto host : { H::AbletonLiveGeneric, H::Reaper, H::UnknownHost })
        CHECK_FALSE (told (P::wrapperType_AudioUnit, host));
}

TEST_CASE ("Scan: the host hears of what there is to save", "[processor][scan][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    struct Listener final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { told += d.nonParameterStateChanged ? 1 : 0; }
        bool heard() { return std::exchange (told, 0) > 0; }
        int told = 0;
    } host;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    h.p.addListener (&host);

    c.setOn (true);
    CHECK (host.heard());
    c.setShape (Shape::split);
    CHECK (host.heard());
    h.play (track, 0.0, 1.0);
    CHECK_FALSE (host.heard());
    h.scan (track, 0.0, songSeconds);
    CHECK (host.heard());
    c.setTrim (one (h.ids()[0]), -3.0f);
    CHECK (host.heard());
    c.beginEdit ("Trim blocks");
    c.moveTrim (h.ids(), -1.0f);
    CHECK_FALSE (host.heard());     // a drag is told once, at its end
    c.endEdit();
    CHECK (host.heard());
    h.p.getUndoManager().undo();
    CHECK (host.heard());
    c.setOptions ({ 20, FadeCurve::linear, 20 });
    CHECK (host.heard());
    c.clearAll();
    CHECK (host.heard());

    const auto session = stateOf (h.p);
    restore (h.p, session);
    CHECK_FALSE (host.heard());
    h.p.removeListener (&host);
}

TEST_CASE ("Scan: a drag that outlasts the scan is a step of its own", "[processor][scan][undo]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    auto& undo = h.p.getUndoManager();
    c.start();
    h.play (track, 0.0, 3.0);
    const auto id = h.ids()[0];
    c.beginEdit ("Trim blocks");
    c.moveTrim (one (id), -3.0f);
    h.stop();
    REQUIRE_FALSE (c.isActive());
    CHECK (find (h.known(), id)->trimDb == Catch::Approx (-3.0f));
    c.moveTrim (one (id), -5.0f);
    c.endEdit();

    const auto trim = [&] { return find (h.known(), id)->trimDb; };
    undo.undo();
    CHECK (trim() == Catch::Approx (0.0f));
    undo.undo();
    CHECK (h.known().empty());
    undo.redo();
    REQUIRE_FALSE (h.known().empty());
    CHECK (trim() == Catch::Approx (0.0f));
    undo.redo();
    CHECK (trim() == Catch::Approx (-5.0f));
}

TEST_CASE ("Scan: a block drawn during a scan goes with it where nothing else is scanned", "[processor][scan][undo]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    c.start();
    h.play (track, 0.0, 3.0);
    const auto drawn = c.add (0.2, 0.3);
    REQUIRE (drawn != 0);
    h.stop();
    REQUIRE (find (h.known(), drawn) != nullptr);
    h.p.getUndoManager().undo();
    CHECK (h.known().empty());
    h.p.getUndoManager().redo();
    CHECK (find (h.known(), drawn) != nullptr);
}

TEST_CASE ("Scan: presets, A/B and automation leave Blocks alone", "[processor][scan][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const myzel::testing::ScratchSession scratch ("HaliteScanTests");
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    myzel::plugin::AbCompare ab (h.p, h.p.getPresets());
    h.scan (track, 0.0, songSeconds);
    h.control().setOn (true);
    h.control().setShape (Shape::spectral);
    h.control().setTrim (one (h.ids()[0]), -2.0f);
    const auto before = h.known();

    REQUIRE (h.p.getPresets().saveUserPreset ("With blocks").wasOk());
    h.p.getPresets().load (3);
    ab.selectSlot (1);
    setParam (h.p, params::shape, 0.0f);
    ab.selectSlot (0);
    CHECK ((h.known() == before));
    CHECK (h.control().isOn());
    CHECK (h.control().shape() == Shape::spectral);
    for (const auto& file : scratch.getPresetDirectory().findChildFiles (juce::File::findFiles, true))
        CHECK_FALSE (file.loadFileAsString().contains ("Song"));
    CHECK_FALSE (h.p.getState().state.getChildWithName (sessionKeys::song).isValid());
}

TEST_CASE ("Scan: the options are heard, undone and saved", "[processor][scan][options]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto track = voice (songSeconds, 48000.0, song);
    Host h;
    auto& c = h.control();
    auto& um = h.p.getUndoManager();
    const auto levelsFit = [&]
    {
        return std::all_of (h.known().blocks.begin(), h.known().blocks.end(), [&] (const Block& b)
                            { return myzel::dsp::isExactly (b.levelDb, levelOf (columnsIn (h.known().stretches[0], b.start, b.end), h.known().options.guardMs)); });
    };

    SECTION ("a guard measures every block again, and its undo gives back every level")
    {
        h.scan (track, 0.0, songSeconds);
        c.setOn (true);
        um.clearUndoHistory();
        const auto before = h.known();
        REQUIRE (before.blocks.size() >= song.size());

        c.beginOptions();
        for (const auto guard : { 5, 15, 0 })
            c.setOptions ({ 30, FadeCurve::linear, guard });
        c.endOptions();
        CHECK (c.options() == Options { 30, FadeCurve::linear, 0 });
        CHECK (levelsFit());
        auto louder = 0;
        for (size_t i = 0; i < before.blocks.size(); ++i)
        {
            CHECK (h.known().blocks[i].levelDb >= before.blocks[i].levelDb);
            louder += h.known().blocks[i].levelDb > before.blocks[i].levelDb ? 1 : 0;
        }
        CHECK (louder > 0);

        // An edit on top, then both back and forth.
        c.setEdges (h.ids()[1], before.blocks[1].start + 0.02, before.blocks[1].end);
        const auto after = h.known();
        um.undo();
        um.undo();
        CHECK (h.known() == before);
        CHECK_FALSE (um.canUndo());
        um.redo();
        um.redo();
        CHECK (h.known() == after);
    }

    SECTION ("out of range is held, nothing new is no step, another edit closes an open one")
    {
        h.scan (track, 0.0, songSeconds);
        um.clearUndoHistory();
        c.setOptions ({ 900, FadeCurve::smooth, 13 });
        CHECK (c.options() == Options { 50, FadeCurve::smooth, 15 });
        um.clearUndoHistory();
        c.setOptions (c.options());
        CHECK_FALSE (um.canUndo());

        c.beginOptions();
        c.setOptions ({ 20, FadeCurve::smooth, 40 });
        c.setTrim (one (h.ids()[0]), -3.0f);
        CHECK_FALSE (c.isSettingOptions());
        um.undo();
        CHECK (c.options().guardMs == 40);
        um.undo();
        CHECK (c.options() == Options { 50, FadeCurve::smooth, 15 });
        CHECK (levelsFit());
    }

    SECTION ("set before and during a scan they hold for what it finds, and undoing the scan leaves them")
    {
        c.setOptions ({ 10, FadeCurve::smooth, 0 });
        c.start();
        h.play (track, 0.0, 3.0);
        CHECK (levelsFit());
        c.beginOptions();
        c.setOptions ({ 10, FadeCurve::smooth, 40 });
        h.play (track, 3.0, songSeconds);
        h.stop();       // the scan ends with the control still held
        REQUIRE (c.state() == ScanState::ready);
        c.endOptions();
        CHECK (levelsFit());
        const auto scanned = h.known();
        um.undo();
        CHECK (h.known().blocks.empty());
        CHECK (c.options().guardMs == 40);
        um.undo();
        CHECK (c.options().guardMs == 0);
        um.redo();
        um.redo();
        CHECK (h.known() == scanned);
        c.clearAll();
        CHECK (c.options().guardMs == 40);
    }

    SECTION ("the session holds them, scanned or not, and an offline render plays them")
    {
        c.setOn (true);
        c.setOptions ({ 40, FadeCurve::linear, 0 });
        HaliteProcessor empty;
        restore (empty, stateOf (h.p));
        CHECK (empty.getScan().options() == c.options());

        h.scan (track, 0.0, songSeconds);
        const auto session = stateOf (h.p);
        const auto played = renderFresh (session, track, 48000.0, true);
        HaliteProcessor again;
        restore (again, session);
        CHECK (again.getScan().song() == h.known());

        c.setOptions ({});
        const auto usual = renderFresh (stateOf (h.p), track, 48000.0, true);
        auto apart = 0.0f;
        for (int i = 0; i < played.getNumSamples(); ++i)
            apart = std::max (apart, std::abs (played.getSample (0, i) - usual.getSample (0, i)));
        CHECK (apart > 1.0e-3f);

        // Another version's, or damaged: held to what this one has.
        auto odd = treeOf (session);
        auto child = odd.getChildWithName (sessionKeys::song);
        child.setProperty ("fade", -7, nullptr);
        child.setProperty ("curve", 9, nullptr);
        child.setProperty ("guard", 1000, nullptr);
        restore (again, save (odd));
        CHECK (again.getScan().options() == Options { 5, FadeCurve::smooth, 40 });
    }
}

TEST_CASE ("Scan: a session never in Blocks saves nothing of it", "[processor][scan][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    HaliteProcessor p;
    const auto tree = treeOf (stateOf (p));
    CHECK_FALSE (tree.hasProperty (sessionKeys::blocksOn));
    CHECK_FALSE (tree.hasProperty (sessionKeys::blockShape));
    CHECK_FALSE (tree.getChildWithName (sessionKeys::song).isValid());

    p.getScan().setOn (true);
    p.getScan().setShape (Shape::spectral);
    const auto on = treeOf (stateOf (p));
    CHECK ((bool) on[sessionKeys::blocksOn]);
    CHECK ((int) on[sessionKeys::blockShape] == (int) Shape::spectral);

    // A shape a newer version may have reads as Wide.
    auto newer = on.createCopy();
    newer.setProperty (sessionKeys::blockShape, 17, nullptr);
    restore (p, save (newer));
    CHECK (p.getScan().shape() == Shape::wide);
    CHECK (p.getScan().isOn());
}

namespace
{
    /** A song of the given length with an ess every 0.6 s, as loud and as uneven as speech. */
    Song longSong (double seconds, unsigned seed = 1)
    {
        myzel::testing::PortableRandom rng (seed);
        Song s;
        s.conditions = { Detection::voice, 4500.0f, 12000.0f, 0.5f, 0.0f, StereoMode::linked, KeySource::internal };
        s.stretches.push_back ({ 12, {} });
        auto level = 150.0f;
        for (int i = 0; i < (int) (seconds / columnSeconds); ++i)
        {
            level = std::clamp (level + rng.uniformFloat (-7.0f, 7.0f), 90.0f, 185.0f);
            s.stretches[0].columns.push_back ({ (std::uint8_t) level, (std::uint8_t) std::clamp (level - 60.0f + rng.uniformFloat (-6.0f, 6.0f), 0.0f, 255.0f) });
        }
        for (int k = 0; 1.0 + 0.6 * k < seconds - 1.0; ++k)
        {
            const auto id = add (s, 1.0 + 0.6 * k, 1.0 + 0.6 * k + rng.uniform (0.05, 0.2));
            auto* b = find (s, id);
            b->byHand = k % 40 == 0;
            b->trimDb = k % 5 == 0 ? (float) (k % 7) - 3.0f : 0.0f;
            b->off = k % 31 == 0;
        }
        return s;
    }
}

TEST_CASE ("SongState: what is read is what was written", "[scan][state]")
{
    for (unsigned seed = 1; seed <= 20; ++seed)
    {
        auto s = longSong (20.0 + seed, seed);
        setEdges (s, s.blocks[3].id, s.blocks[3].start - 0.0123456789, s.blocks[3].end + 0.00317);
        s.stretches.push_back ({ 90000, { { 1, 2 }, { 255, 0 }, { 0, 255 } } });
        s.outdated = { { 100, 200, false }, { 300, 400, true } };
        s.nextId = 5000 + seed;
        const auto tree = songState::write (s);
        CHECK ((songState::read (tree) == s));
        CHECK ((songState::read (juce::ValueTree::fromXml (tree.toXmlString())) == s));

        // The packed columns of an earlier write serve again where nothing changed, and nowhere else.
        auto next = s;
        next.blocks[2].off = ! next.blocks[2].off;
        next.stretches[1].columns[1].peak = 77;
        CHECK (songState::write (next, &s, tree).isEquivalentTo (songState::write (next)));
        next.stretches.erase (next.stretches.begin());
        CHECK (songState::write (next, &s, tree).isEquivalentTo (songState::write (next)));
    }

    // Before the song's start.
    Song early;
    early.stretches.push_back ({ -400, std::vector<Column> (300, Column { 100, 50 }) });
    REQUIRE (add (early, -1.5, -1.25) != 0);
    CHECK ((songState::read (songState::write (early)) == early));
}

TEST_CASE ("SongState: a damaged session loses what is damaged, and no more", "[scan][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto whole = longSong (30.0);
    const auto tree = songState::write (whole);
    CHECK (songState::read ({}).empty());
    CHECK (songState::read (juce::ValueTree ("Song")).empty());

    const auto with = [&] (const char* id, const juce::var& value, bool inStretch)
    {
        auto t = tree.createCopy();
        (inStretch ? t.getChild (0) : t).setProperty (id, value, nullptr);
        return songState::read (t);
    };
    for (const auto& bad : { juce::var ("!!"), juce::var (""), juce::var (juce::String::repeatedString ("A", 5000)), juce::var ("20.H4sIAAAAAAAA") })
    {
        CHECK (with ("columns", bad, true).stretches.empty());
        CHECK ((with ("columns", bad, true).blocks == whole.blocks));
    }
    // More columns than there are, more than there may be, less than none, no number.
    for (const auto& bad : { juce::var ((juce::int64) whole.stretches[0].columns.size() + 1), juce::var ((juce::int64) songState::mostColumns + 1), juce::var ((juce::int64) 1 << 62),
                             juce::var (-5), juce::var ("many"), juce::var (0) })
        CHECK (with ("count", bad, true).stretches.empty());
    CHECK (with ("first", (juce::int64) 1 << 61, true).stretches.empty());
    CHECK ((with ("detection", 99, false).conditions.detection == Detection::voice));
    CHECK (std::isfinite (with ("detectLow", "nan", false).conditions.detectLowHz));

    const auto blocks = [&] (const char* text) { return with ("blocks", text, false).blocks; };
    CHECK (blocks ("1 1.0 2.0 -5.00; 2 nan 3.0 -5.0; 3 3.0 inf 1.0; 4 1e5 2e5 1; 5 5.0 4.0 1.0; 6 6.0 6.001 1.0; 7 7.0 8.0 -3.0 trim=x; 8 9.0 9.5 -3.00").size() == 2);
    CHECK (blocks ("1 1.0 2.0 -5.00; 1 3.0 4.0 -5.00; 2 1.5 2.5 1.0; 0 5.0 6.0 1.0; -3 7.0 8.0 1.0").size() == 1);
    CHECK (blocks ("99999999999999999999999 1.0 2.0 1.0; 3 99999999999999999999 2.0 1.0; ;;; ; 3").empty());
    REQUIRE (blocks ("9 1.0 2.0 -5.00 trim=-900 newword").size() == 1);
    CHECK (blocks ("9 1.0 2.0 -5.00 trim=-900 newword")[0].trimDb == Catch::Approx (-trimLimitDb));
    CHECK (with ("nextId", -1, false).nextId > whole.blocks.back().id);
    CHECK (with ("outdated", "5 1; 3 9 unit; 4 12; x y; 20 30", false).outdated.size() == 2);

    // Bytes flipped anywhere in a whole session: read or refused, never a crash.
    HaliteProcessor p;
    p.getScan().setOn (true);
    auto state = treeOf (stateOf (p));
    state.appendChild (tree.createCopy(), nullptr);
    restore (p, save (state));
    CHECK ((p.getScan().song() == whole));
    const auto text = state.toXmlString().toStdString();
    myzel::testing::PortableRandom rng (9);
    for (int i = 0; i < 300; ++i)
    {
        auto damaged = text;
        for (int k = 0; k < 1 + i % 5; ++k)
            damaged[(size_t) rng.uniform (0.0, (double) damaged.size() - 1.0)] = (char) rng.uniform (32.0, 126.0);
        if (const auto xml = juce::parseXML (juce::String (damaged)))
        {
            juce::MemoryBlock m;
            juce::AudioProcessor::copyXmlToBinary (*xml, m);
            restore (p, m);
        }
    }
}

TEST_CASE ("SongState: the size of a session and the time of a save, 5 minutes", "[scan][state]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto s = longSong (300.0);
    HaliteProcessor p;
    p.getScan().setOn (true);
    auto state = treeOf (stateOf (p));
    const auto empty = stateOf (p).getSize();
    state.appendChild (songState::write (s), nullptr);
    restore (p, save (state));
    REQUIRE (p.getScan().song().blocks.size() == s.blocks.size());

    const auto timed = [] (auto&& what)
    {
        auto best = 1.0e9;
        for (int i = 0; i < 5; ++i)
        {
            const auto from = std::chrono::steady_clock::now();
            what (i);
            best = std::min (best, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count());
        }
        return best;
    };
    const auto id = one (p.getScan().song().blocks[3].id);
    const auto edit = timed ([&] (int i) { p.getScan().setTrim (id, (float) i - 7.0f); });
    const auto afterEdit = timed ([&] (int i) { p.getScan().setTrim (id, (float) i + 7.0f); stateOf (p); }) - edit;
    const auto again = timed ([&] (int) { stateOf (p); });
    const auto session = stateOf (p);
    const auto load = timed ([&] (int) { restore (p, session); });
    const auto message = "session " + juce::String (session.getSize() / 1024.0, 1) + " KB (without the song " + juce::String (empty / 1024.0, 1) + "), " + juce::String ((int) s.blocks.size())
                         + " blocks; an edit " + juce::String (edit, 2) + " ms, a save after it " + juce::String (afterEdit, 2) + " ms, the next save " + juce::String (again, 2) + " ms, a restore " + juce::String (load, 2) + " ms";
    INFO (message);
    CHECK (session.getSize() < 400 * 1024);
    CHECK (afterEdit < 200.0);
    if (std::getenv ("HALITE_SCAN_REPORT") != nullptr)
        WARN (message);
}
