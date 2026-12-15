#include "support/GateCases.h"

#include "common/dsp/Interpolators.h"
#include "dsp/machines/clean/CleanMachine.h"

#include <catch2/catch_test_macros.hpp>

#include <complex>
#include <limits>

using namespace mulberry;
using namespace mulberry::analysis;

namespace
{
    // The gates measure the forward echo: Reverse off (B 0; the shared default 0.5 is half reversed).
    gates::GateOptions cleanGates()
    {
        gates::GateOptions o;
        o.timeToleranceSamples = 0.1;
        o.paramB = 0.0f;
        o.holdParamB = 0.0f;
        return o;
    }

    dsp::ChainSettings clean (float timeMs, float feedback = 0.0f, float reverse = 0.0f)
    {
        auto s = wetOnly (Machine::clean);
        s.timeMs = { timeMs, timeMs };
        s.feedback = feedback;
        s.paramB = reverse;
        return s;
    }
}

TEST_CASE ("Clean: the first echo lands within 0.1 sample of Time", "[clean]")
{
    for (const auto fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto ms : { 1.0f, 3.7f, 123.456f, 375.0f, 1000.0f / 3.0f, 2999.9f })
        {
            dsp::EchoChain chain;
            chain.prepare (fs, 256);
            // The Drive stage's delay comes off the read, which floors at the sinc's own minimum:
            // Time 1 ms at 44.1 kHz lands there (PLAN.md, Deviations 29).
            const auto earliest = (double) (dsp::drive::DriveStage::latencySamples + dsp::WindowedSinc::half);
            const auto expected = std::max ((double) ms * 0.001 * fs, earliest);
            const auto length = (size_t) expected + 2000;
            const auto out = render (chain, clean (ms), impulse (length, fs), length);

            const auto from = (size_t) std::max (0.0, expected - 40.0);
            const auto tau = groupDelay (out.left, from, from + 80, 1000.0, fs);
            INFO (fs << " Hz, " << ms << " ms: expected " << expected << ", measured " << tau);
            CHECK (std::abs (tau - expected) < 0.1);
        }
}

TEST_CASE ("Clean: per-pass loss is below 0.1 dB to 10 kHz and 0.5 dB at 16 kHz at any fraction", "[clean]")
{
    const auto& sinc = dsp::WindowedSinc::instance();
    double worst10 = 0.0, worst16 = 0.0, over = -100.0;

    for (int p = 0; p <= dsp::WindowedSinc::phases; p += 8)
    {
        const auto& k = sinc.kernel (p);
        auto gain = [&k] (double hz)
        {
            const auto w = 2.0 * std::numbers::pi * hz / 48000.0;
            std::complex<double> h {};
            for (int j = 0; j < dsp::WindowedSinc::taps; ++j)
                h += (double) k[(size_t) j] * std::polar (1.0, -w * j);
            return toDb (std::abs (h));
        };
        for (double hz = 20.0; hz <= 10000.0; hz *= 1.05)
            worst10 = std::min (worst10, gain (hz));
        worst16 = std::min (worst16, gain (16000.0));
        for (double hz = 20.0; hz < 24000.0; hz *= 1.02)
            over = std::max (over, gain (hz));
    }

    INFO ("worst to 10 kHz " << worst10 << " dB, at 16 kHz " << worst16 << " dB, peak " << over << " dB");
    CHECK (sinc.dcGain() > 0.9998f);
    CHECK (worst10 > -0.1);
    CHECK (worst16 > -0.5);
    CHECK (over <= 0.0);        // never above unity: safe at 100 % feedback
}

TEST_CASE ("Clean: silence in gives exact silence out", "[clean]")
{
    for (const auto reverse : { 0.0f, 1.0f })
    {
        dsp::EchoChain chain;
        chain.prepare (48000.0, 256);
        auto s = clean (120.0f, 0.9f, reverse);
        s.wobble = 0.5f;
        s.diffuse = 0.5f;
        const auto n = (size_t) (48000 * 30);
        const auto out = render (chain, s, impulse (n, 48000.0, 0.5f), n);
        INFO ("Reverse " << reverse);
        CHECK (peak (out.left, n - 48000) == 0.0);
        CHECK (peak (out.right, n - 48000) == 0.0);
    }
}

TEST_CASE ("Clean: repeats keep their level at 100 % and grow above it into a bounded runaway", "[clean]")
{
    const auto fs = 48000.0;
    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto t = 250.0f;
    const auto n = (size_t) (fs * 4.0);
    const auto in = toneBurst (1000.0, fs, 0.1, 0.01, n);
    const auto out = render (chain, clean (t, 1.0f), in, n);
    const auto period = (size_t) (t * 0.001 * fs);
    const auto first = toneAmplitude (out.left, period + 480, 3840, 1000.0, fs);
    const auto tenth = toneAmplitude (out.left, 10 * period + 480, 3840, 1000.0, fs);
    INFO ("first " << toDb (first) << " dB, tenth " << toDb (tenth) << " dB");
    CHECK (std::abs (toDb (tenth / first)) < 0.05);
}

//==============================================================================
// Reverse (Param B): the output reads play each window of the memory backwards; the loop stays
// forward. The windows start at the slot's first sample unless a host grid is given.

namespace
{
    /** A decaying 440 Hz burst (sharp attack, 60 ms decay) at `at`, on both inputs. */
    Stereo decayingBurst (size_t total, double fs, size_t at, float amplitude = 0.3f)
    {
        auto in = Stereo::silence (total, fs);
        for (size_t i = at; i < total; ++i)
        {
            const auto t = (double) (i - at) / fs;
            const auto v = (float) (amplitude * std::exp (-t / 0.06) * std::sin (2.0 * std::numbers::pi * 440.0 * t));
            in.left[i] = in.right[i] = v;
        }
        return in;
    }

    struct Segment
    {
        double energy = 0.0, centroid = 0.0;
        size_t loudest = 0;
    };

    Segment segment (const std::vector<float>& x, size_t from, size_t to)
    {
        Segment r;
        double weighted = 0.0, top = -1.0;
        for (size_t i = from; i < std::min (to, x.size()); ++i)
        {
            const auto e = (double) x[i] * x[i];
            r.energy += e;
            weighted += (double) i * e;
            if (e > top)
            {
                top = e;
                r.loudest = i;
            }
        }
        r.centroid = r.energy > 0.0 ? weighted / r.energy : 0.0;
        return r;
    }

    /** Arrival (samples) of an impulse's reversed copy: its group delay at 1 kHz around `near`. */
    double arrival (const std::vector<float>& x, double near, double fs)
    {
        const auto from = (size_t) std::max (0.0, near - 0.002 * fs);
        return groupDelay (x, from, from + (size_t) (0.004 * fs), 1000.0, fs);
    }
}

TEST_CASE ("Clean: Reverse plays every repeat backwards, each Feedback squared the last's energy", "[clean][reverse]")
{
    double worstStep = 0.0, worstAttack = 0.0;
    for (const auto fs : { 44100.0, 48000.0, 96000.0 })
        for (const auto ms : { 375.0f, 1000.0f })
        {
            const auto fb = 0.5f;
            const auto period = (double) dsp::msToSamples (ms, fs);
            const auto seam = (size_t) (0.02 * fs);
            // The burst starts 5 ms into a window, so its reversed attack lands 5 ms before a window's end.
            const auto at = (size_t) (0.005 * fs);
            const auto total = (size_t) (8.0 * period);
            dsp::EchoChain chain;
            chain.prepare (fs, 256);
            const auto out = render (chain, clean (ms, fb, 1.0f), decayingBurst (total, fs, at), total);
            REQUIRE (allFinite (out));

            std::vector<Segment> repeats;
            for (int k = 1; k <= 5; ++k)
                repeats.push_back (segment (out.left, (size_t) ((double) k * period), (size_t) ((double) (k + 1) * period) + seam));

            for (size_t k = 0; k < repeats.size(); ++k)
            {
                const auto& r = repeats[k];
                const auto attack = (double) (k + 2) * period - (double) at;
                INFO (fs << " Hz, " << ms << " ms, repeat " << k + 1 << ": loudest at " << r.loudest << ", centroid " << r.centroid
                         << ", reversed attack due at " << attack);
                CHECK ((double) r.loudest > r.centroid);
                CHECK (std::abs ((double) r.loudest - attack) < 0.003 * fs);
                worstAttack = std::max (worstAttack, 1000.0 * std::abs ((double) r.loudest - attack) / fs);
                if (k > 0)
                {
                    const auto stepDb = 10.0 * std::log10 (r.energy / repeats[k - 1].energy);
                    INFO ("energy step " << stepDb << " dB, Feedback squared " << toDb (fb));
                    CHECK (std::abs (stepDb - toDb (fb)) <= 0.1);
                    worstStep = std::max (worstStep, std::abs (stepDb - toDb (fb)));
                }
            }
        }
    WARN ("reversed repeats: energy step off Feedback squared by at most " << worstStep << " dB, loudest point within "
                                                                          << worstAttack << " ms of the reversed attack");
}

TEST_CASE ("Clean: Reverse leaves the loop gain at 100 % as it is", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto n = (size_t) (20.0 * fs);
    auto in = Stereo::silence (n, fs);
    const auto noise = pinkNoise ((size_t) (0.5 * fs), 21u);
    for (size_t i = 0; i < noise.size(); ++i)
        in.left[i] = in.right[i] = 0.25f * noise[i];

    for (const auto ms : { 500.0f, 1000.0f })
    {
        std::array<double, 2> slope {};
        for (size_t b = 0; b < 2; ++b)
        {
            dsp::EchoChain chain;
            chain.prepare (fs, 256);
            const auto out = render (chain, clean (ms, 1.0f, (float) b), in, n);
            const auto level = [&] (double a, double z) { return toDb (rms (out.left, (size_t) (a * fs), (size_t) (z * fs)) + rms (out.right, (size_t) (a * fs), (size_t) (z * fs))); };
            slope[b] = (level (18.0, 20.0) - level (2.0, 4.0)) / 16.0;
        }
        WARN ("loop gain at 100 %, " << ms << " ms: " << slope[0] << " dB/s forward, " << slope[1] << " dB/s reversed");
        CHECK (std::abs (slope[1] - slope[0]) <= 0.01);
    }
}

TEST_CASE ("Clean: Reverse's seams, a Time change and a B sweep do not click", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto in = sine (330.0, fs, 6.0, 0.25);
    auto steady = clean (300.0f, 0.0f, 1.0f);
    steady.wobble = 0.0f;

    auto crestOf = [&] (const SettingsAt& at)
    {
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        return clickCrestDb (render (chain, at, in, in.size()).left, (std::int64_t) fs);
    };

    const auto forward = crestOf ([&] (size_t) { auto s = steady; s.paramB = 0.0f; return s; });
    const auto seams = crestOf ([&] (size_t) { return steady; });
    // Half way a tone with whole cycles in Time cancels its own reverse (NOTES.md): 307 ms leaves a level to measure against.
    const auto half = crestOf ([&] (size_t) { auto s = steady; s.paramB = 0.5f; s.timeMs = { 307.0f, 307.0f }; return s; });
    const auto timeChange = crestOf ([&] (size_t pos)
    {
        auto s = steady;
        if (pos >= (size_t) (2.0 * fs))
            s.timeMs = { 450.0f, 450.0f };
        return s;
    });
    const auto sweep = crestOf ([&] (size_t pos)
    {
        // Jumps 0 -> 1 -> 0, then a slow ride up and back.
        const auto t = (double) pos / fs;
        auto s = steady;
        s.paramB = t < 1.5 ? 0.0f : t < 2.5 ? 1.0f : t < 3.0 ? 0.0f : (float) std::clamp (1.0 - std::abs (t - 4.5) / 1.5, 0.0, 1.0);
        return s;
    });

    WARN ("3rd-difference crest: forward " << forward << " dB, steady at B 1 " << seams << " dB, at B 0.5 " << half
                                           << " dB, Time 300 -> 450 ms " << timeChange << " dB, B 0 -> 1 -> 0 " << sweep << " dB");
    CHECK (seams <= -60.0);
    CHECK (half <= -60.0);
    CHECK (timeChange <= -60.0);
    CHECK (sweep <= -60.0);
}

TEST_CASE ("Clean: Reverse's equal-power seams swing a steady tone's level as measured", "[clean][reverse]")
{
    // Old and new reads of a steady tone are coherent, 2 W f cycles apart: in phase a seam lifts the level by up to 3 dB,
    // half a cycle off it dips through a null (NOTES.md, Reverse). The sweep steps 2 W f by a quarter cycle, 300 ms windows.
    const auto fs = 48000.0;
    const auto window = 0.3;
    auto s = clean (300.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;
    const auto steadyDb = toDb (0.25 / std::sqrt (2.0));
    double worstRise = 0.0, worstFall = 0.0;

    for (const auto cycles : { 198.0, 198.25, 198.5, 198.75, 202.2 })
    {
        const auto hz = cycles / (2.0 * window);
        const auto in = sine (hz, fs, 4.0, 0.25);
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, s, in, in.size());

        // 10 ms RMS every millisecond over seven seams.
        double rise = -100.0, fall = 100.0;
        for (auto from = (size_t) fs; from + 480 < (size_t) (3.5 * fs); from += 48)
        {
            const auto db = toDb (rms (out.left, from, from + 480)) - steadyDb;
            rise = std::max (rise, db);
            fall = std::min (fall, db);
        }
        WARN (hz << " Hz (2 W f = " << cycles << "): 10 ms level " << fall << " .. +" << rise << " dB");
        worstRise = std::max (worstRise, rise);
        worstFall = std::min (worstFall, fall);
    }
    // Measured +2.7 / -7.5 dB: the limits catch a seam law or length that swings more.
    WARN ("seam level swing, steady tones at B 1: +" << worstRise << " / " << worstFall << " dB");
    CHECK (worstRise <= 3.2);
    CHECK (worstFall >= -9.0);
}

TEST_CASE ("Clean: Reverse's windows sit on the host's grid, and re-align within a seam after a jump", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto bpm = 120.0;
    const auto samplesPerBeat = 60.0 * fs / bpm;
    const auto beats = 0.5;                                     // Time 1/8 at 120 BPM: 250 ms windows
    const auto window = beats * samplesPerBeat;
    const auto seam = 0.02 * fs;
    const auto ppq0 = 0.300013;                                 // the grid sits between samples
    const auto jumpAt = (size_t) 30208;                         // a block boundary
    const auto jumpBy = 0.37;
    const auto ppqAt = [&] (double i) { return ppq0 + i / samplesPerBeat + (i >= (double) jumpAt ? jumpBy : 0.0); };
    // The next grid line (a whole multiple of `beats` in ppq) after sample i, as a sample position.
    const auto nextLine = [&] (double i)
    {
        const auto p = ppqAt (i);
        return i + (std::floor (p / beats + 1.0) * beats - p) * samplesPerBeat;
    };

    auto s = clean (250.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;
    const auto n = (size_t) (3.0 * fs);
    const auto x = (size_t) 10800;                              // mid-window before the jump
    auto y = jumpAt + 1500;                                     // after the jump's seam: the next mid-window
    while (std::abs ((nextLine ((double) y) - (double) y) - 0.5 * window) > 1.0)
        ++y;
    // The window the jump re-aligns to started on the grid line before it; 5 ms after one seam it plays z alone.
    const auto relocked = nextLine ((double) jumpAt) - window;
    const auto heardZ = (double) jumpAt + seam + 0.005 * fs;
    const auto z = (size_t) std::lround (2.0 * relocked - heardZ);

    auto in = Stereo::silence (n, fs);
    for (const auto i : { x, y, z })
        in.left[i] = in.right[i] = 0.5f;

    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, [&] (size_t pos)
    {
        auto at = s;
        at.gridValid = true;
        at.gridPpq = ppqAt ((double) pos);
        at.gridBpm = bpm;
        return at;
    }, in, n);

    // An impulse at i in a window ending at e comes back reversed at 2 e - i.
    std::array<double, 4> error {};
    for (size_t k = 0; k < 2; ++k)
    {
        const auto i = k == 0 ? x : y;
        const auto line = nextLine ((double) i);
        const auto heard = arrival (out.left, 2.0 * line - (double) i, fs);
        const auto boundary = 0.5 * (heard + (double) i);
        INFO ("impulse at " << i << ": window ends at " << boundary << ", grid line at " << line);
        CHECK (std::abs (boundary - line) <= 1.0);
        error[k] = boundary - line;
    }
    {
        const auto heard = arrival (out.left, heardZ, fs);
        const auto start = 0.5 * (heard + (double) z);
        INFO ("impulse at " << z << ": heard at " << heard << " in a window from " << start << ", grid line at " << relocked);
        CHECK (std::abs (start - relocked) <= 1.0);
        error[2] = start - relocked;
    }

    // Without a grid the windows run free from the slot's start.
    dsp::EchoChain free;
    free.prepare (fs, 256);
    auto single = Stereo::silence (n, fs);
    single.left[18000] = single.right[18000] = 0.5f;
    const auto loose = render (free, s, single, n);
    const auto heard = arrival (loose.left, 2.0 * 2.0 * window - 18000.0, fs);
    error[3] = 0.5 * (heard + 18000.0) - 2.0 * window;
    INFO ("free running: window ends at " << 0.5 * (heard + 18000.0) << ", expected " << 2.0 * window);
    CHECK (std::abs (error[3]) <= 1.0);
    WARN ("window ends vs the grid: " << error[0] << " samples, after a jump " << error[1] << ", re-aligned one seam after the jump "
                                       << error[2] << ", free running " << error[3]);
}

TEST_CASE ("Clean: a host loop of whole windows keeps the window playing; any other jump seams", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto samplesPerBeat = 24000.0;                        // 120 BPM; Time 1/8: windows of half a beat
    const auto jumpAt = (size_t) 72192;                         // a block boundary, mid-window
    const auto n = (size_t) (3.0 * fs);
    const auto in = sine (330.0, fs, 3.0, 0.25);
    auto s = clean (250.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;

    const auto withJump = [&] (double jump)
    {
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        return render (chain, [&] (size_t pos)
        {
            auto at = s;
            at.gridValid = true;
            at.gridBpm = 120.0;
            at.gridPpq = 0.300013 + (double) pos / samplesPerBeat + (pos >= jumpAt ? jump : 0.0);
            return at;
        }, in, n);
    };

    // A DAW cycle four beats long lands on the window already playing: no seam, the same output.
    const auto straight = withJump (0.0);
    const auto looped = withJump (-4.0);
    double worst = 0.0;
    for (size_t i = 0; i < n; ++i)
        worst = std::max (worst, (double) std::abs (looped.left[i] - straight.left[i]));
    CHECK (worst <= 1.0e-6);

    // A jump by a part of a window re-aligns through a seam, without a click.
    const auto moved = withJump (-0.37);
    double moves = 0.0;
    for (size_t i = jumpAt; i < jumpAt + (size_t) (0.02 * fs); ++i)
        moves = std::max (moves, (double) std::abs (moved.left[i] - straight.left[i]));
    const auto crest = clickCrestDb (moved.left, (std::int64_t) fs);
    WARN ("host loop of 4 beats: worst difference " << worst << "; a jump of 0.37 beats: " << moves << " apart within the seam, crest "
                                                   << crest << " dB");
    CHECK (moves > 0.01);
    CHECK (crest <= -60.0);
}

TEST_CASE ("Clean: a tempo change keeps Reverse's windows on the beat, without a seam or a click", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto changeAt = (size_t) 60160;                       // a block boundary, mid-window
    const auto ppq0 = 0.300013;
    // 120 BPM, then 100 BPM; Time 1/4 follows the tempo.
    const auto bpmAt = [&] (size_t pos) { return pos < changeAt ? 120.0 : 100.0; };
    const auto ppqAt = [&] (double i)
    {
        return i < (double) changeAt ? ppq0 + i / 24000.0 : ppq0 + (double) changeAt / 24000.0 + (i - (double) changeAt) / 28800.0;
    };
    // The sample at which ppq reaches p (p after the change).
    const auto sampleAt = [&] (double p) { return (double) changeAt + (p - ppqAt ((double) changeAt)) * 28800.0; };

    auto s = clean (500.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;
    const auto settingsAt = [&] (size_t pos)
    {
        auto at = s;
        const auto bpm = bpmAt (pos);
        at.timeMs = { (float) (60000.0 / bpm), (float) (60000.0 / bpm) };
        at.gridValid = true;
        at.gridBpm = bpm;
        at.gridPpq = ppqAt ((double) pos);
        return at;
    };

    // An impulse before the change, in the window the change runs through, and one a window after it.
    const auto n = (size_t) (5.0 * fs);
    const auto x = (size_t) 52000;
    const auto y = (size_t) 100000;
    auto in = Stereo::silence (n, fs);
    in.left[x] = in.right[x] = 0.5f;
    in.left[y] = in.right[y] = 0.5f;
    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, settingsAt, in, n);

    double worst = 0.0;
    for (const auto i : { x, y })
    {
        // Its window ends on the next whole beat, wherever the tempo put it.
        const auto line = sampleAt (std::floor (ppqAt ((double) i)) + 1.0);
        const auto heard = arrival (out.left, 2.0 * line - (double) i, fs);
        INFO ("impulse at " << i << ": window ends at " << 0.5 * (heard + (double) i) << ", beat at " << line);
        CHECK (std::abs (0.5 * (heard + (double) i) - line) <= 1.0);
        worst = std::max (worst, std::abs (0.5 * (heard + (double) i) - line));
    }

    dsp::EchoChain toneChain;
    toneChain.prepare (fs, 256);
    const auto crest = clickCrestDb (render (toneChain, settingsAt, sine (330.0, fs, 5.0, 0.25), n).left, (std::int64_t) fs);
    WARN ("tempo 120 -> 100 BPM at B 1: window ends within " << worst << " samples of the beat, crest " << crest << " dB");
    CHECK (crest <= -60.0);
}

TEST_CASE ("Clean: a slower tempo never stretches a reversed window past the memory", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto dropAt = (size_t) 24064;                         // a block boundary half a second in
    const auto ppqAt = [&] (double i) { return i < (double) dropAt ? 1.3e-5 + i / 48000.0 : 1.3e-5 + (double) dropAt / 48000.0 + (i - (double) dropAt) / 96000.0; };
    // A 4-beat window at 60 BPM; at 30 BPM it would last 7.5 s, past the 6.4 s a reversed read can reach.
    auto s = clean (4000.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;
    const auto settingsAt = [&] (size_t pos)
    {
        auto at = s;
        at.gridValid = true;
        at.gridBpm = pos < dropAt ? 60.0 : 30.0;
        at.gridPpq = ppqAt ((double) pos);
        return at;
    };

    const auto n = (size_t) (16.0 * fs);
    const auto at = (size_t) (0.1 * fs);
    dsp::EchoChain chain;
    chain.prepare (fs, 256);
    const auto out = render (chain, settingsAt, decayingBurst (n, fs, at), n);
    REQUIRE (allFinite (out));

    // The window re-aligns at its length in samples (4 s = 2 beats at 30 BPM), so it ends on beat 2 and the burst
    // comes back reversed in the next window; a stretched read would stall at the memory's end and play it forward.
    const auto end = (double) dropAt + (2.0 - ppqAt ((double) dropAt)) * 96000.0;
    const auto r = segment (out.left, (size_t) end, (size_t) (end + 4.0 * fs));
    const auto attack = 2.0 * end - (double) at;
    const auto total = segment (out.left, 0, n).energy;
    const auto elsewhere = total - r.energy;
    WARN ("tempo 60 -> 30 BPM in a 4-beat window: reversed attack at " << (double) r.loudest / fs << " s (due " << attack / fs
                                                                       << " s), energy elsewhere " << 10.0 * std::log10 (elsewhere / total + 1.0e-30) << " dB");
    CHECK ((double) r.loudest > r.centroid);
    CHECK (std::abs ((double) r.loudest - attack) < 0.003 * fs);
    CHECK (elsewhere <= 1.0e-6 * total);

    dsp::EchoChain toneChain;
    toneChain.prepare (fs, 256);
    const auto crest = clickCrestDb (render (toneChain, settingsAt, sine (330.0, fs, 16.0, 0.25), n).left, (std::int64_t) fs);
    WARN ("the same with a steady tone: crest " << crest << " dB");
    CHECK (crest <= -60.0);
}

TEST_CASE ("Clean: Reverse ignores a host grid it cannot use", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto n = (size_t) (2.0 * fs);
    auto s = clean (250.0f, 0.0f, 1.0f);
    s.wobble = 0.0f;
    auto in = Stereo::silence (n, fs);
    in.left[18000] = in.right[18000] = 0.5f;

    dsp::EchoChain reference;
    reference.prepare (fs, 256);
    const auto free = render (reference, s, in, n);

    for (const auto& [ppq, bpm] : { std::pair { std::numeric_limits<double>::quiet_NaN(), 120.0 },
                                    std::pair { 1.0, std::numeric_limits<double>::infinity() },
                                    std::pair { 1.0, 0.0 } })
    {
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, [&] (size_t)
        {
            auto at = s;
            at.gridValid = true;
            at.gridPpq = ppq;
            at.gridBpm = bpm;
            return at;
        }, in, n);
        INFO ("ppq " << ppq << ", " << bpm << " BPM");
        CHECK (allFinite (out));
        CHECK (std::equal (out.left.begin(), out.left.end(), free.left.begin(), [] (float a, float b) { return ! (a < b) && ! (a > b); }));
    }
}

TEST_CASE ("Clean: Reverse reads Off below 0.5 % and Reverse above 99.5 %, and plays exactly that", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto n = (size_t) (2.0 * fs);
    auto in = Stereo::silence (n, fs);
    const auto noise = pinkNoise (n, 9u);
    for (size_t i = 0; i < n; ++i)
        in.left[i] = in.right[i] = 0.2f * noise[i];

    const auto renderAt = [&] (float b)
    {
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        return render (chain, clean (180.0f, 0.6f, b), in, n);
    };
    const auto equalTo = [] (const Stereo& a, const Stereo& b)
    {
        const auto same = [] (float u, float v) { return ! (u < v) && ! (u > v); };
        return std::equal (a.left.begin(), a.left.end(), b.left.begin(), same) && std::equal (a.right.begin(), a.right.end(), b.right.begin(), same);
    };

    CHECK (equalTo (renderAt (0.004f), renderAt (0.0f)));
    CHECK (equalTo (renderAt (0.996f), renderAt (1.0f)));
    CHECK_FALSE (equalTo (renderAt (0.006f), renderAt (0.0f)));

    // Ridden down to 0.4 %, B glides to exactly 0: once settled the output is the forward machine's, bit for bit.
    const auto ridden = [&] (float to)
    {
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        return render (chain, [&] (size_t pos) { return clean (180.0f, 0.6f, pos < (size_t) (0.5 * fs) ? 0.8f : to); }, in, n);
    };
    const auto a = ridden (0.004f), b = ridden (0.0f);
    const auto from = (long) fs;
    CHECK (std::equal (a.left.begin() + from, a.left.end(), b.left.begin() + from, [] (float u, float v) { return ! (u < v) && ! (u > v); }));
}

TEST_CASE ("Clean: Reverse at 0 is an exact bypass, also after it was up", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto n = (size_t) (4.0 * fs);
    auto in = Stereo::silence (n, fs);
    const auto noise = pinkNoise (n, 5u);
    for (size_t i = 0; i < n; ++i)
        in.left[i] = in.right[i] = 0.2f * noise[i];
    auto s = clean (180.0f, 0.6f, 0.0f);
    s.wobble = 0.5f;

    dsp::EchoChain a, b;
    a.prepare (fs, 256);
    b.prepare (fs, 256);
    const auto plain = render (a, s, in, n);
    const auto ridden = render (b, [&] (size_t pos)
    {
        auto r = s;
        r.paramB = pos >= (size_t) (0.5 * fs) && pos < (size_t) (1.5 * fs) ? 0.8f : 0.0f;
        return r;
    }, in, n);

    // The loop never reverses, so once B has glided back to 0 the output is the forward one, bit for bit.
    const auto from = (long) (2.0 * fs);
    CHECK (std::equal (plain.left.begin() + from, plain.left.end(), ridden.left.begin() + from));
    CHECK (std::equal (plain.right.begin() + from, plain.right.end(), ridden.right.begin() + from));
}

TEST_CASE ("Clean: Hold keeps a reversed loop for a minute", "[clean][reverse]")
{
    const auto r = gates::holdDrift (Machine::clean, 48000.0, 60.0, 0.5f, 1.0f);
    WARN ("Hold at Reverse 100 %: worst octave-band drift " << r.worstBandDriftDb << " dB, seam crest " << r.seamCrestDb
                                                            << " dB (steady " << r.steadyCrestDb << " dB)");
    CHECK (r.worstBandDriftDb <= 0.5);
    CHECK (r.seamExcessDb() <= 0.0);
}

TEST_CASE ("Clean: Dual and Ping-Pong reverse on both sides", "[clean][reverse]")
{
    const auto fs = 48000.0;
    for (const auto mode : { Mode::dual, Mode::pingPong })
    {
        auto s = clean (375.0f, 0.5f, 1.0f);
        s.timeMs = { 375.0f, mode == Mode::dual ? 500.0f : 375.0f };
        s.plan.mode = mode;
        const auto total = (size_t) (4.0 * fs);
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, s, decayingBurst (total, fs, (size_t) (0.005 * fs)), total);
        REQUIRE (allFinite (out));

        for (size_t side = 0; side < 2; ++side)
        {
            const auto& x = side == 0 ? out.left : out.right;
            const auto window = (double) dsp::msToSamples (s.timeMs[mode == Mode::dual ? side : 0], fs);
            const auto loudest = peak (x);
            int reversed = 0, heard = 0;
            for (int k = 1; (double) (k + 1) * window < (double) total; ++k)
            {
                const auto r = segment (x, (size_t) ((double) k * window), (size_t) ((double) (k + 1) * window + 0.02 * fs));
                if (std::sqrt (r.energy) < 0.05 * loudest)
                    continue;
                ++heard;
                reversed += (double) r.loudest > r.centroid ? 1 : 0;
            }
            INFO ((mode == Mode::dual ? "Dual" : "Ping-Pong") << ", side " << side << ": " << reversed << " of " << heard << " repeats reversed");
            CHECK (heard >= 3);
            CHECK (reversed == heard);
        }
    }
}

// A 1 ms window crossfades over 0.5 ms: the seam's own curvature reads about -40 dB here, a step near 0 dB.
TEST_CASE ("Clean: Reverse at a 1 ms Time stays finite and click-free", "[clean][reverse]")
{
    const auto fs = 48000.0;
    const auto in = sine (330.0, fs, 3.0, 0.25);
    for (const auto mode : { Mode::single, Mode::pattern })
    {
        auto s = clean (1.0f, 0.5f, 1.0f);
        s.plan.mode = mode;
        s.plan.steps = 16;
        s.plan.stepLevels.fill (1.0f);
        dsp::EchoChain chain;
        chain.prepare (fs, 256);
        const auto out = render (chain, s, in, in.size());
        const auto crest = clickCrestDb (out.left, (std::int64_t) fs);
        WARN ((mode == Mode::single ? "Single" : "Pattern 16") << " at 1 ms, Reverse 100 %: 3rd-difference crest " << crest << " dB");
        CHECK (allFinite (out));
        CHECK (crest <= -30.0);
    }
}

TEST_CASE ("Clean: Reverse's CPU stays within budget", "[clean][reverse][.perf]")
{
    // Part way (B 0.5) every output read is read forward and reversed: the dearest setting. Full Reverse reads one.
    for (const auto b : { 0.5f, 1.0f })
    {
        const auto single = gates::cpuPercent (Machine::clean, Mode::single, 10.0, 0.5f, b);
        const auto pattern = gates::cpuPercent (Machine::clean, Mode::pattern, 10.0, 0.5f, b);
        WARN ("Clean at Reverse " << 100.0f * b << " %: " << single << " % (Single), +" << pattern - single << " % (Pattern, 16 steps)");
        CHECK (single <= info (Machine::clean).cpuBudgetPercent);
        // Pattern's allowance is 1.5 %, 2 % with Reverse part way (PLAN.md, Performance budget).
        CHECK (pattern - single <= (b < 1.0f ? 2.0 : 1.5));
    }
}

MULBERRY_MACHINE_GATES (Machine::clean, "Clean", "[clean]", cleanGates())
