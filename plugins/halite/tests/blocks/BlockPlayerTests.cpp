// BlockPlayer in the chain: the blocks' gain curve against cuts made by hand, its place in the song, transport, plans.

#include "PlayerRun.h"

#include "common/testing/Allocations.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>

using namespace halite;
using namespace halite::testing;

namespace
{
    SongAudio noiseSong (double seconds, double rate, std::int64_t origin = 0)
    {
        const auto n = samplesFor (seconds, rate);
        return { { pinkNoise (n, 0.1, 3), pinkNoise (n, 0.08, 4) }, origin };
    }

    /** Every kind of neighbour: alone, sharing an edge, 4 ms apart (their fades overlap), uncut, off, the shortest, the deepest. */
    std::vector<blocks::Block> mixedBlocks()
    {
        std::vector<blocks::Block> list { blockAt (0.2001, 0.2703, -5.0f), blockAt (0.4, 0.4617, -8.0f, -6.0f), blockAt (0.4617, 0.5312, -11.0f),
                                          blockAt (0.6137, 0.6791, -4.0f, 4.0f), blockAt (0.6831, 0.75, -2.0f), blockAt (0.8, 0.86, -40.0f),
                                          blockAt (0.9, 0.95, -3.0f), blockAt (1.0503, 1.0653, 0.0f, -20.0f), blockAt (1.2, 1.31, -7.0f) };
        list[6].off = true;
        return list;
    }

    struct Error
    {
        double fade = 0.0, plateau = 0.0;   // of the signal's peak
        int notAligned = 0;                 // samples between blocks that are not the input bit for bit
    };

    /** What the host played, sample by sample, against the reference. */
    Error errorOf (const Host& host, const SongAudio& song, const Channels& out, const std::vector<blocks::Block>& list, const blocks::Options& options = {})
    {
        Error e;
        auto peak = 0.0;
        for (const auto& x : song.channels)
            for (const auto v : x)
                peak = std::max (peak, (double) std::abs (v));
        const auto threshold = host.settings.detector.thresholdDb, range = host.settings.detector.rangeDb;
        const auto latency = (size_t) host.latency();
        for (size_t c = 0; c < out.size(); ++c)
            for (size_t i = 0; i + latency < out[c].size(); ++i)
            {
                const auto position = host.played[i];
                const auto x = song.at (c, position), y = out[c][i + latency];
                const auto seconds = (double) position / host.rate;
                const auto gain = handGain (list, seconds, threshold, range, options);
                const auto off = std::abs ((double) y - gain * x) / peak;
                if (! isPlateau (list, seconds, host.rate, options))
                    e.fade = std::max (e.fade, off);
                else
                    e.plateau = std::max (e.plateau, off);
                if (isPlateau (list, seconds, host.rate, options) && gain >= 1.0 && ! sameBits (x, y))
                    ++e.notAligned;
            }
        return e;
    }

    /** The B-spline through the hops cannot follow a raised cosine's ends more closely (blocks/NOTES.md, Where it acts). */
    double fadeLimit (double rate) { return rate < 50000.0 ? 1.1e-3 : (rate < 100000.0 ? 2.5e-4 : 1.0e-4); }

    /** A voice with an ess every 0.4 s, for what the live detector does. */
    SongAudio voiceSong (double seconds, double rate)
    {
        const auto n = samplesFor (seconds, rate);
        auto left = vowel (150.0, n, rate, 0.1, 1), right = vowel (150.0, n, rate, 0.09, 2);
        const auto ess = bandNoise (4500.0, 12000.0, n, rate, 3, 0.05);
        for (int start = samplesFor (0.2, rate); start < n; start += samplesFor (0.4, rate))
            for (auto* x : { &left, &right })
                *x = sum (*x, gated (ess, start, start + samplesFor (0.12, rate), rate));
        return { { left, right }, 0 };
    }

    bool sameOutput (const Channels& a, const Channels& b, size_t from = 0)
    {
        for (size_t c = 0; c < a.size(); ++c)
            if (a[c].size() != b[c].size() || std::memcmp (a[c].data() + from, b[c].data() + from, (a[c].size() - from) * sizeof (float)) != 0)
                return false;
        return true;
    }
}

TEST_CASE ("Player: Wide cuts, crossfades and pulls down as by hand, at every rate and latency", "[player][place]")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto latency : { LatencyMode::normal, LatencyMode::live })
            for (const auto lookahead : { 0.0f, 5.0f, 10.0f })
            {
                const auto song = noiseSong (1.6, rate);
                const auto list = mixedBlocks();
                Host host (rate, latency);
                host.settings.detector.lookaheadMs = lookahead;
                host.chain.blockPlayer().publish (planOf (list, { scanned (song, rate, 0.0, 1.6, 11) }));
                host.position = 1237;
                const auto out = host.play (song, (int) (1.55 * rate));
                const auto e = errorOf (host, song, out, list);
                INFO (rate << " Hz, latency " << (int) latency << ", look-ahead " << lookahead << " ms: fades " << e.fade << ", plateaus " << e.plateau);
                CHECK (e.fade <= fadeLimit (rate));
                CHECK (e.plateau <= 1.0e-6);
                CHECK (e.notAligned == 0);
            }
}

TEST_CASE ("Player: every length and curve of the fades is the one an engineer would draw", "[player][place][options]")
{
    using blocks::FadeCurve;
    constexpr auto rate = 48000.0;
    for (const auto curve : { FadeCurve::smooth, FadeCurve::linear })
        for (const auto ms : { 5, 10, 25, 50 })
            for (const auto latency : { LatencyMode::normal, LatencyMode::live })
            {
                const blocks::Options options { ms, curve, 20 };
                const auto song = noiseSong (1.6, rate);
                const auto list = mixedBlocks();
                Host host (rate, latency);
                host.chain.blockPlayer().publish (planOf (list, { scanned (song, rate, 0.0, 1.6) }, Detection::voice, options));
                const auto e = errorOf (host, song, host.play (song, (int) (1.55 * rate)), list, options);
                INFO ("curve " << (int) curve << ", " << ms << " ms, latency " << (int) latency << ": fades " << e.fade << ", plateaus " << e.plateau);
                if (juce::SystemStats::getEnvironmentVariable ("HALITE_FADE_REPORT", {}).isNotEmpty())
                    std::printf ("curve %d, %2d ms, latency %d: fades %.1e, plateaus %.1e\n", (int) curve, ms, (int) latency, e.fade, e.plateau);
                // As measured (blocks/NOTES.md, Options): the hops round a line's corners, and 5 ms are seven of them.
                CHECK (e.fade <= (curve == FadeCurve::linear ? (ms < 10 ? 1.6e-2 : 6.0e-3) : (ms < 10 ? 5.0e-3 : 1.1e-3)));
                CHECK (e.plateau <= 1.0e-6);
                CHECK (e.notAligned == 0);
            }
}

TEST_CASE ("Player: fades keep to their room, whatever the blocks and the length", "[player][options]")
{
    myzel::testing::PortableRandom rng (11);
    for (int round = 0; round < 200; ++round)
    {
        std::vector<blocks::Block> list;
        for (auto at = 0.1; list.size() < 12;)
        {
            const auto length = rng.uniform (0.0, 1.0) < 0.4 ? rng.uniform (0.015, 0.03) : rng.uniform (0.03, 0.2);
            list.push_back (blockAt (at, at + length, 0.0f));
            at += length + (rng.uniform (0.0, 1.0) < 0.4 ? 0.0 : rng.uniform (0.0, 0.06));
        }
        const auto ms = (int) std::lround (rng.uniform (5.0, 50.0));
        const auto curve = round % 2 == 0 ? blocks::FadeCurve::smooth : blocks::FadeCurve::linear;
        auto most = 0.0, least = 1.0;
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto f = blocks::fadesOf (list, i, ms);
            REQUIRE ((f.in <= ms / 1000.0 && f.out <= ms / 1000.0 && f.in > 0.0 && f.out > 0.0));
            least = std::min (least, blocks::shareOf (list[i], f, curve, 0.5 * (list[i].start + list[i].end)));
        }
        for (auto t = 0.0; t < list.back().end + 0.05; t += 0.0003)
        {
            auto sum = 0.0;
            for (size_t i = 0; i < list.size(); ++i)
                sum += blocks::shareOf (list[i], blocks::fadesOf (list, i, ms), curve, t);
            most = std::max (most, sum);
        }
        INFO ("round " << round << ", " << ms << " ms");
        CHECK (most <= 1.0 + 1.0e-9);
        CHECK (least >= 1.0 - 1.0e-9);
    }
}

TEST_CASE ("Player: a start inside a block has its gain from the first sample, seeks and loops keep every block in place", "[player][transport]")
{
    for (const auto rate : { 44100.0, 48000.0 })
        for (const auto latency : { LatencyMode::normal, LatencyMode::live })
            for (const auto size : { 512, 61 })
            {
                // The song starts before 0: a pre-roll.
                const auto origin = -(std::int64_t) (0.5 * rate);
                const auto song = noiseSong (2.1, rate, origin);
                auto list = mixedBlocks();
                list.insert (list.begin(), blockAt (-0.31, -0.22, -5.0f));
                Host host (rate, latency);
                host.sizes = { size };
                host.chain.blockPlayer().publish (planOf (list, { scanned (song, rate, -0.5, 1.6) }));

                Channels out;
                const auto go = [&] (double from, double to)
                {
                    host.position = (std::int64_t) (from * rate);
                    host.play (song, (int) ((to - from) * rate), out);
                };
                go (-0.27, 0.1);                    // from inside a block, over 0
                for (int pass = 0; pass < 3; ++pass)
                    go (0.24, 0.43);                // a loop that starts and ends inside blocks
                go (1.25, 1.4);
                go (0.4617, 0.479);                 // a little over the latency
                go (0.7, 1.5);
                go (0.2, 0.25);                     // out of a block, to where none is
                go (0.55, 0.6);
                const auto e = errorOf (host, song, out, list);
                INFO (rate << " Hz, latency " << (int) latency << ", blocks of " << size << ": fades " << e.fade << ", plateaus " << e.plateau);
                CHECK (e.fade <= fadeLimit (rate));
                CHECK (e.plateau <= 1.0e-6);
                CHECK (e.notAligned == 0);
            }
}

TEST_CASE ("Player: strays of the host's position that add up are followed", "[player][transport]")
{
    constexpr auto rate = 48000.0;
    const auto song = noiseSong (1.6, rate);
    const std::vector<blocks::Block> list { blockAt (1.0, 1.1, 0.0f) };
    Host host (rate);
    host.chain.blockPlayer().publish (planOf (list, { scanned (song, rate, 0.0, 1.6) }));
    host.beforeBlock = [&] (std::int64_t p) { host.position = p + (p < 40000 ? 4 : 0); };
    const auto out = host.play (song, (int) (1.4 * rate));
    CHECK (errorOf (host, song, out, list).plateau <= 1.0e-6);
}

TEST_CASE ("Player: off, without a plan, without a play head or stopped, the chain is Auto bit for bit", "[player][identity]")
{
    constexpr auto rate = 48000.0;
    const auto song = voiceSong (1.5, rate);
    const auto run = [&] (Shape shape, LatencyMode latency, bool on, bool plan, bool known, bool playing)
    {
        Host host (rate, latency);
        host.sizes = { 512, 33, 1, 700 };
        host.settings.blocksOn = on;
        host.settings.shape = on ? Shape::split : shape;
        host.settings.blockShape = on ? shape : Shape::wide;
        host.settings.detector.harshOn = true;
        host.known = known;
        host.playing = playing;
        if (plan)
            host.chain.blockPlayer().publish (planOf (mixedBlocks(), { scanned (song, rate, 0.0, 1.5) }));
        const auto out = host.play (song, (int) (1.5 * rate));
        CHECK (host.chain.blockPlayer().following() <= 0.0f);
        CHECK_FALSE (host.chain.blockPlayer().hasChanged());
        return out;
    };

    for (const auto shape : { Shape::split, Shape::spectral, Shape::wide })
        for (const auto latency : { LatencyMode::normal, LatencyMode::live })
        {
            INFO ("shape " << (int) shape << ", latency " << (int) latency);
            const auto live = run (shape, latency, false, false, true, true);
            CHECK (sameOutput (live, run (shape, latency, false, true, true, true)));
            CHECK (sameOutput (live, run (shape, latency, true, false, true, true)));
            CHECK (sameOutput (run (shape, latency, false, false, false, false), run (shape, latency, true, true, false, false)));
            CHECK (sameOutput (run (shape, latency, false, false, true, false), run (shape, latency, true, true, true, false)));
        }
}

TEST_CASE ("Player: only blocks cut in a scanned stretch, the live detector outside, a raised cosine between them", "[player][stretch]")
{
    constexpr auto rate = 48000.0;
    // An ess that never stops: the live detector cuts all the way through.
    const auto n = samplesFor (2.0, rate);
    const auto ess = bandNoise (4500.0, 12000.0, n, rate, 3, 0.05);
    const SongAudio song { { sum (vowel (150.0, n, rate, 0.05), ess), ess }, 0 };

    Host live (rate);
    live.settings.blocksOn = false;
    live.settings.shape = Shape::wide;
    const auto liveOut = live.play (song, n);

    Host host (rate);
    host.chain.blockPlayer().publish (planOf ({}, { scanned (song, rate, 0.6, 1.0), scanned (song, rate, 1.005, 1.4) }));
    const auto out = host.play (song, n);

    auto worst = 0.0;
    auto wrong = 0, cut = 0;
    const auto latency = host.latency();
    for (size_t c = 0; c < 2; ++c)
        for (int i = samplesFor (0.3, rate); i < n - latency; ++i)
        {
            const auto t = i / rate;
            const auto x = song.channels[c][(size_t) i], y = out[c][(size_t) (i + latency)], l = liveOut[c][(size_t) (i + latency)];
            const auto share = risen (t - 0.6) * risen (1.0 - t) + risen (t - 1.005) * risen (1.4 - t);
            const auto away = [&] (double edge) { return std::abs (t - edge) > 0.009; };
            if (away (0.6) && away (1.0025) && away (1.4))
                wrong += sameBits (y, share > 0.5 ? x : l) ? 0 : 1;
            else
                worst = std::max (worst, std::abs ((double) y - (l + share * ((double) x - l))));
            cut += std::abs (l) < 0.8f * std::abs (x) ? 1 : 0;
        }
    CHECK (cut > n);        // the live detector has something to do everywhere
    CHECK (wrong == 0);
    INFO ("the transitions are off by " << worst << " (peak 0.25)");
    CHECK (worst <= 1.0e-3);
}

TEST_CASE ("Player: Threshold and Range move the blocks at once, smoothly, and land exactly", "[player][threshold]")
{
    constexpr auto rate = 48000.0;
    const auto n = samplesFor (1.5, rate);
    const SongAudio song { { sine (330.0, n, rate, 0.5), sine (330.0, n, rate, 0.5) }, 0 };

    for (const auto detection : { Detection::voice, Detection::allround })
    {
        const std::vector<blocks::Block> list { blockAt (0.2, 1.4, -10.0f) };
        Host host (rate);
        host.settings.detector.rangeDb = 24.0f;
        host.settings.detector.thresholdDb = detection == Detection::voice ? -16.0f : 24.0f;
        host.settings.detector.thresholdAbsDb = detection == Detection::voice ? 0.0f : -16.0f;
        host.chain.blockPlayer().publish (planOf (list, { scanned (song, rate, 0.0, 1.5) }, detection));
        // The settings' detection is another matter: the plan's levels are in its own unit.
        host.settings.detector.detection = detection == Detection::voice ? Detection::allround : Detection::voice;
        host.sizes = { 480 };
        host.beforeBlock = [&] (std::int64_t p)
        {
            auto& d = host.settings.detector;
            (detection == Detection::voice ? d.thresholdDb : d.thresholdAbsDb) = p >= 24000 ? -22.0f : -16.0f;
            d.rangeDb = p >= 48000 ? 3.0f : 24.0f;
        };
        const auto out = host.play (song, n);

        const auto cutAt = [&] (double seconds)
        {
            // The largest of a period, both ways.
            const auto from = samplesFor (seconds, rate);
            auto x = 0.0f, y = 0.0f;
            for (int i = 0; i < 145; ++i)
            {
                x = std::max (x, std::abs (song.channels[0][(size_t) (from + i)]));
                y = std::max (y, std::abs (out[0][(size_t) (from + i + host.latency())]));
            }
            return 20.0 * std::log10 (x / y);
        };
        INFO ("detection " << (int) detection);
        CHECK (std::abs (cutAt (0.45) - 6.0) < 1.0e-5);
        CHECK (cutAt (0.505) > 6.5);
        CHECK (cutAt (0.52) > 11.0);
        CHECK (std::abs (cutAt (0.6) - 12.0) < 1.0e-5);
        CHECK (std::abs (cutAt (0.95) - 12.0) < 1.0e-5);
        CHECK (std::abs (cutAt (1.1) - 3.0) < 1.0e-5);
    }
}

TEST_CASE ("Player: the host's block size never moves a bit", "[player][sizes]")
{
    for (const auto rate : { 44100.0, 48000.0 })
        for (const auto latency : { LatencyMode::normal, LatencyMode::live })
            for (const auto shape : { Shape::wide, Shape::split, Shape::spectral })
            {
                const auto song = voiceSong (1.6, rate);
                // Another rhythm from the middle on, so that the comparison gives up on the way.
                auto played = song;
                auto other = noiseSong (1.6, rate);
                for (auto& x : other.channels)
                    for (int i = 0; i < (int) x.size(); ++i)
                        x[(size_t) i] *= (i / samplesFor (0.04, rate)) % 3 == 0 ? 1.0f : 0.05f;
                for (size_t c = 0; c < 2; ++c)
                    std::copy (other.channels[c].begin() + samplesFor (0.8, rate), other.channels[c].end(), played.channels[c].begin() + samplesFor (0.8, rate));

                Channels first;
                for (const auto size : { 512, 1, 37, 441, 4096 })
                {
                    Host host (rate, latency);
                    host.settings.blockShape = shape;
                    host.settings.detector.harshOn = true;
                    host.sizes = { size };
                    host.position = 4321;
                    host.chain.blockPlayer().publish (planOf (mixedBlocks(), { scanned (song, rate, 0.1, 1.5) }));
                    const auto out = host.play (played, samplesFor (1.4, rate));
                    CHECK (host.chain.blockPlayer().hasChanged());
                    if (first.empty())
                        first = out;
                    INFO (rate << " Hz, latency " << (int) latency << ", shape " << (int) shape << ", blocks of " << size);
                    CHECK (sameOutput (first, out));
                }
            }
}

TEST_CASE ("Player: every shape and stereo mode gives the block its cut", "[player][shapes]")
{
    constexpr auto rate = 48000.0;
    const auto n = samplesFor (1.2, rate);
    // Inside the Detect band, so that Split and Spectral lose what Wide does; the sides differ, so mid and side both hold it.
    const SongAudio song { { bandNoise (6000.0, 9000.0, n, rate, 3, 0.05), bandNoise (6000.0, 9000.0, n, rate, 4, 0.05) }, 0 };

    for (const auto shape : { Shape::wide, Shape::split, Shape::spectral })
        for (const auto stereo : { StereoMode::linked, StereoMode::unlinked, StereoMode::mid, StereoMode::side })
            for (const auto latency : { LatencyMode::normal, LatencyMode::live })
                for (const auto wanted : { 6.0f, 14.0f })
                {
                    // Range 6: the deeper cut is the user's trim.
                    Host host (rate, latency);
                    host.settings.blockShape = shape;
                    host.settings.shape = Shape::spectral;
                    host.settings.detector.stereo = stereo;
                    host.settings.detector.detection = Detection::allround;
                    host.settings.detector.rangeDb = 6.0f;
                    host.chain.blockPlayer().publish (planOf ({ blockAt (0.4, 0.9, 20.0f, 6.0f - wanted) }, { scanned (song, rate, 0.0, 1.2) }));
                    const auto out = host.play (song, n);

                    const auto& status = host.chain.status();
                    const auto falls = shape == Shape::spectral && latency == LatencyMode::live;
                    CHECK (status.shape.load() == (int) (falls ? Shape::split : shape));
                    CHECK (status.fallback.load() == (int) (falls ? dsp::ShapeFallback::live : dsp::ShapeFallback::none));

                    const auto component = [&] (const Channels& x, int from, int to)
                    {
                        auto power = 0.0;
                        for (int i = from; i < to; ++i)
                        {
                            const auto l = (double) x[0][(size_t) i], r = (double) x[1][(size_t) i];
                            const auto v = stereo == StereoMode::mid ? l + r : (stereo == StereoMode::side ? l - r : l);
                            power += v * v;
                        }
                        return 10.0 * std::log10 (power);
                    };
                    const auto from = samplesFor (0.45, rate), to = samplesFor (0.85, rate);
                    const auto cut = component (song.channels, from, to) - component (out, from + host.latency(), to + host.latency());
                    INFO ("shape " << (int) shape << ", stereo " << (int) stereo << ", latency " << (int) latency << ": " << cut << " dB of " << wanted);
                    CHECK (std::abs (cut - wanted) < (shape == Shape::wide ? 1.0e-3 : 0.3));
                    CHECK (firstDifference ({ out[0].begin(), out[0].begin() + samplesFor (0.38, rate) }, song.channels[0], host.latency()) == -1);
                }
}

TEST_CASE ("Player: Split and Spectral give a voice's ess its cut in Voice", "[player][shapes]")
{
    constexpr auto rate = 48000.0;
    const auto n = samplesFor (1.2, rate);
    const auto ess = gated (bandNoise (5500.0, 10000.0, n, rate, 3, 0.05), samplesFor (0.5, rate), samplesFor (0.8, rate), rate);
    const auto voice = sum (vowel (150.0, n, rate, 0.1), ess);
    const SongAudio song { { voice, voice }, 0 };

    const auto bandDb = [&] (const Samples& x, int from, int to)
    {
        std::array<myzel::dsp::TptSvf, 4> highPass;
        constexpr std::array<double, 4> qs { 0.5097956, 0.6013449, 0.8999762, 2.5629154 };
        for (size_t i = 0; i < 4; ++i)
            highPass[i].setCoefficients (5500.0, qs[i], rate);
        auto power = 0.0;
        for (int i = 0; i < to; ++i)
        {
            auto v = (double) x[(size_t) i];
            for (auto& f : highPass)
                v = f.processHighpass (v);
            power += i >= from ? v * v : 0.0;
        }
        return 10.0 * std::log10 (power);
    };

    for (const auto shape : { Shape::split, Shape::spectral })
        for (const auto wanted : { 4.0f, 8.0f, 16.0f, 24.0f })
        {
            Host host (rate);
            host.settings.blockShape = shape;
            host.chain.blockPlayer().publish (planOf ({ blockAt (0.5, 0.8, 0.0f, 8.0f - wanted) }, { scanned (song, rate, 0.0, 1.2) }));
            const auto out = host.play (song, n);
            const auto from = samplesFor (0.53, rate), to = samplesFor (0.77, rate);
            const auto cut = bandDb (voice, from, to) - bandDb (out[0], from + host.latency(), to + host.latency());
            INFO ("shape " << (int) shape << ": " << cut << " dB of " << wanted);
            CHECK (std::abs (cut - wanted) < (wanted > 20.0f ? 2.0 : 0.5));
        }
}

TEST_CASE ("Player: a new plan crossfades in, the old one comes back, and none is lost", "[player][plans]")
{
    constexpr auto rate = 48000.0;
    const auto n = samplesFor (1.0, rate);
    const SongAudio song { { sine (330.0, n, rate, 0.5), sine (330.0, n, rate, 0.5) }, 0 };
    const auto stretch = scanned (song, rate, 0.0, 1.0);
    const auto withCut = [&] (float trimDb) { return planOf ({ blockAt (0.1, 0.9, -20.0f, trimDb) }, { stretch }); };

    Host host (rate);
    auto& player = host.chain.blockPlayer();
    player.publish (withCut (-6.0f));
    host.sizes = { 480 };
    Channels out;
    const auto gainAt = [&] (size_t outputSample) { return (double) out[0][outputSample] / song.channels[0][outputSample - (size_t) host.latency()]; };
    const auto gainOf = [] (double db) { return std::pow (10.0, -db / 20.0); };
    host.play (song, 19200, out);
    player.publish (withCut (-12.0f));
    host.play (song, 1440, out);
    // The change is over a fade after it was taken, to the end of a hop and the B-spline's reach.
    CHECK (std::abs (gainAt ((size_t) (19200 + host.latency() + 480 + 96)) - gainOf (12.0)) < 1.0e-6);

    // The next one is taken and its predecessor not collected: the one after waits, and only the newest of those counts.
    player.publish (withCut (-9.0f));
    host.sizes = { 240 };
    host.play (song, 240, out);
    player.publish (withCut (-1.0f));
    player.publish (withCut (-3.0f));
    host.play (song, 9600, out);
    const auto waited = out[0].size();
    player.collect();
    host.play (song, 4800, out);
    CHECK (std::abs (gainAt (19150) - gainOf (6.0)) < 1.0e-6);
    CHECK (std::abs (gainAt (waited - 50) - gainOf (9.0)) < 1.0e-6);
    CHECK (std::abs (gainAt (out[0].size() - 50) - gainOf (3.0)) < 1.0e-6);
}

TEST_CASE ("Player: plans published while the audio runs are played whole", "[player][plans][threads]")
{
    constexpr auto rate = 48000.0;
    const auto song = noiseSong (0.5, rate);
    const auto stretch = scanned (song, rate, 0.0, 0.5);

    blocks::BlockPlayer player;
    player.prepare (rate);
    std::atomic<bool> stop { false };
    std::atomic<int> taken { 0 };
    std::thread publisher ([&]
    {
        for (int i = 0; i < 4000 && ! stop; ++i)
        {
            // Every block of a plan has one cut: a mix of two plans stays between 3 and 9 dB.
            std::vector<blocks::Block> list;
            for (int b = 0; b < 24; ++b)
                list.push_back (blockAt (0.02 * b, 0.02 * (b + 1), -20.0f, -3.0f - (float) (i % 7)));
            player.publish (planOf (std::move (list), { stretch }));
            player.collect();
            if (i % 8 == 0)
                std::this_thread::yield();
        }
        stop = true;
    });

    auto wrong = 0;
    dsp::DetectorSettings settings;
    for (int pass = 0; pass < 100000 && ! stop; ++pass)
    {
        player.beginBlock (true, true, settings);
        player.restart();
        for (std::int64_t p = 0; p < 12000; p += 512)
        {
            player.beginBlock (true, true, settings);
            for (int h = 1; h <= 16; ++h)
            {
                dsp::DetectorFrame f;
                f.position = f.reductionPosition = p + h * 32;
                player.hop (f, 15);
                const auto db = f.reductions[0].essDb;
                if (p > 1024 && player.following() >= 1.0f)
                {
                    wrong += db >= 2.999f && db <= 9.001f ? 0 : 1;
                    ++taken;
                }
            }
        }
    }
    stop = true;
    publisher.join();
    CHECK (wrong == 0);
    CHECK (taken > 0);
}

TEST_CASE ("Player: the audio thread allocates and frees nothing", "[player][realtime]")
{
    constexpr auto rate = 48000.0;
    const auto song = noiseSong (3.0, rate);
    const auto stretch = scanned (song, rate, 0.0, 3.0);
    std::vector<blocks::Block> list;
    for (int b = 0; b < 100; ++b)
        list.push_back (blockAt (0.03 * b, 0.03 * b + 0.02, -10.0f));

    dsp::HaliteChain chain;
    chain.prepare (rate, 4096, 2, LatencyMode::normal);
    myzel::testing::PortableRandom random (7);
    Samples left (4096), right (4096);
    long counted = 0;
    for (int block = 0; block < 600; ++block)
    {
        if (block % 3 == 0)
        {
            for (auto& b : list)
                b.trimDb = (float) random.uniform (-12.0, 6.0);
            chain.blockPlayer().publish (planOf (list, { stretch }));
        }
        dsp::ChainSettings s;
        s.blocksOn = block % 11 != 0;
        s.blockShape = static_cast<Shape> ((block / 7) % numShapes);
        s.detector.stereo = static_cast<StereoMode> ((block / 13) % numStereoModes);
        s.detector.latency = (block / 50) % 2 == 0 ? LatencyMode::normal : LatencyMode::live;
        s.detector.thresholdDb = (float) random.uniform (-30.0, 0.0);
        const auto n = 1 + (int) random.uniform (0.0, 4095.0);
        const auto position = (std::int64_t) random.uniform (-5000.0, 120000.0);
        for (int i = 0; i < n; ++i)
        {
            left[(size_t) i] = song.at (0, position + i);
            right[(size_t) i] = song.at (1, position + i);
        }
        std::array<float*, 2> channels { left.data(), right.data() };

        myzel::testing::CountAllocations counter;
        chain.process (channels.data(), 2, n, s, nullptr, 0, { position, block % 17 != 0, block % 19 != 0 });
        counter.stop();
        counted += counter.count();
    }
    CHECK (counted == 0);
}

namespace
{
    struct ClickScene
    {
        const char* name;
        std::function<void (Host&, std::int64_t sample)> change;     // with the samples played so far
    };

    /** The 3rd-difference crest of steady sines through a scene (tests/reduction/ClickTests.cpp). */
    double crestOf (const ClickScene& scene, Shape shape, LatencyMode latency, const blocks::Options& options = {})
    {
        constexpr auto rate = 48000.0;
        const auto n = samplesFor (3.0, rate);
        const Channels in { sine (330.0, n, rate, 0.25), sine (330.0, n, rate, 0.2, 1.1) };
        Host host (rate, latency);
        host.settings.blockShape = shape;
        host.settings.detector.rangeDb = 12.0f;

        // A steady level everywhere: whatever the transport does, the scan recognises it.
        const SongAudio song { { Samples ((size_t) n, 0.25f) }, 0 };
        const auto stretch = scanned (song, rate, 0.0, 3.0);
        const auto plan = [stretch, options] (float trimDb)
        {
            std::vector<blocks::Block> list;
            for (int b = 0; b < 14; ++b)
                list.push_back (blockAt (0.2 * b + 0.05, 0.2 * b + 0.15, -9.0f, trimDb));
            return planOf (std::move (list), { stretch }, Detection::voice, options);
        };
        host.chain.blockPlayer().publish (plan (0.0f));

        const juce::ScopedNoDenormals noDenormals;
        auto out = in;
        for (int i = 0; i + 256 <= n; i += 256)
        {
            if (std::string (scene.name) == "Plans" && i % 4864 == 0)
            {
                host.chain.blockPlayer().collect();
                host.chain.blockPlayer().publish (plan (i % 9728 == 0 ? -12.0f : 6.0f));
            }
            if (scene.change)
                scene.change (host, i);
            std::array<float*, 2> channels { out[0].data() + i, out[1].data() + i };
            host.chain.process (channels.data(), 2, 256, host.settings, nullptr, 0, { host.position, host.known, host.playing });
            if (host.playing)
                host.position += 256;
        }
        const auto from = samplesFor (0.1, rate) + host.latency(), to = n - 256;
        return std::max (clickCrestDb (out[0], from, to), clickCrestDb (out[1], from, to));
    }

    std::vector<ClickScene> clickScenes()
    {
        return {
            { "Edges", {} },
            { "Plans", {} },
            { "Blocks on and off", [] (Host& h, std::int64_t i) { h.settings.blocksOn = (i / 17920) % 2 == 0; } },
            { "Threshold in steps", [] (Host& h, std::int64_t i) { h.settings.detector.thresholdDb = (i / 3840) % 2 == 0 ? -25.0f : -5.0f; } },
            { "Threshold, every block", [] (Host& h, std::int64_t i) { h.settings.detector.thresholdDb = (float) (-15.0 + 8.0 * std::sin ((double) i / 48000.0 * 11.0)); } },
            { "Range in steps", [] (Host& h, std::int64_t i) { h.settings.detector.rangeDb = (i / 3840) % 2 == 0 ? 2.0f : 12.0f; } },
            // Stops inside a block, starts again between two.
            { "Stop and start", [] (Host& h, std::int64_t i)
              {
                  const auto playing = i % 24064 < 14592;
                  if (playing && ! h.playing)
                      h.position = 0;
                  h.playing = playing;
              } },
            { "Loop between blocks", [] (Host& h, std::int64_t) { if (h.position >= 19200) h.position = 0; } },
            { "The play head goes", [] (Host& h, std::int64_t i) { h.known = i < 44032; } },
        };
    }
}

TEST_CASE ("Player: no clicks from edges, plans, the mode, the transport, Threshold and Range", "[player][clicks]")
{
    for (const auto& scene : clickScenes())
        for (const auto shape : { Shape::wide, Shape::split, Shape::spectral })
            for (const auto latency : { LatencyMode::normal, LatencyMode::live })
            {
                const auto crest = crestOf (scene, shape, latency);
                INFO (scene.name << ", shape " << (int) shape << ", latency " << (int) latency << ": " << crest << " dB");
                CHECK (crest <= -60.0);
            }
}

TEST_CASE ("Player: no clicks from the shortest and the longest fades, smooth or linear", "[player][clicks][options]")
{
    const auto scenes = clickScenes();
    for (const auto scene : { 0, 1 })   // edges and plans
        for (const auto curve : { blocks::FadeCurve::smooth, blocks::FadeCurve::linear })
            for (const auto ms : { 5, 50 })
                for (const auto shape : { Shape::wide, Shape::split, Shape::spectral })
                    for (const auto latency : { LatencyMode::normal, LatencyMode::live })
                    {
                        const auto crest = crestOf (scenes[(size_t) scene], shape, latency, { ms, curve, 20 });
                        INFO (scenes[(size_t) scene].name << ", curve " << (int) curve << ", " << ms << " ms, shape " << (int) shape << ", latency " << (int) latency << ": " << crest << " dB");
                        CHECK (crest <= -60.0);
                    }
}

TEST_CASE ("Player: click report", "[.report]")
{
    std::printf ("\n3rd-difference crest (dB), 330 Hz sines, 9 dB blocks:\n  %-32s %8s %8s\n", "", "Wide N", "Wide L");
    for (const auto& scene : clickScenes())
        std::printf ("  %-32s %8.1f %8.1f\n", scene.name, crestOf (scene, Shape::wide, LatencyMode::normal), crestOf (scene, Shape::wide, LatencyMode::live));
}
