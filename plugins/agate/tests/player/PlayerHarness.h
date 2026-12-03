#pragma once

#include "dsp/player/ZonePlayer.h"

#include "common/dsp/Oversampler2x.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <numbers>
#include <vector>

// What the player tests share: a sample built as the loader builds it (plane E the file, plane O the
// half-band of ../../src/dsp/player/NOTES.md, The 2× source, summed as the stream area sums it), a
// stream ring over it, the engine's drive on the absolute 16-sample grid, and the measures of Gates 2
// and 3 (a double FFT under a Kaiser window, the fundamental by least squares).

namespace agate::testing
{

using player::Pos;
using player::Tier;

inline const char* tierName (Tier t)
{
    switch (t)
    {
        case Tier::draft: return "Draft";
        case Tier::standard: return "Standard";
        case Tier::high: return "High";
        case Tier::render: return "Render";
    }
    return "?";
}

inline constexpr std::array<Tier, 4> allTiers { Tier::draft, Tier::standard, Tier::high, Tier::render };

//==============================================================================
/** The folded half-band O[i] = Σ g[k]·(E[i − k] + E[i + 1 + k]), k = 0 … 47, from LinearPhaseHalfBand<47> at 135.7 dB. */
inline const std::array<double, 48>& halfBandTaps()
{
    static const auto taps = []
    {
        std::array<double, 48> g {};
        const myzel::dsp::LinearPhaseHalfBand<47> filter (135.7);
        for (int k = 0; k < 48; ++k)
            g[(size_t) k] = 2.0 * filter.coefficient (47 - k);
        return g;
    }();
    return taps;
}

/** A file in memory with both planes, padded, behind a SampleData whose regions the test chooses. */
class TestSample
{
public:
    static constexpr int margin = stream::padFrames + 64;

    TestSample (std::vector<std::vector<float>> channelData, double rate)
        : file (std::move (channelData))
    {
        data.fileRate = rate;
        data.channels = (int) file.size();
        data.frames = (std::int64_t) file[0].size();

        const auto& g = halfBandTaps();
        for (size_t c = 0; c < file.size(); ++c)
        {
            auto& e = even[c];
            auto& o = odd[c];
            e.assign ((size_t) data.frames + 2 * margin, 0.0f);
            o.assign (e.size(), 0.0f);
            std::copy (file[c].begin(), file[c].end(), e.begin() + margin);

            const auto* x = e.data() + margin;
            auto* y = o.data() + margin;
            for (std::int64_t i = -stream::padFrames; i < data.frames + stream::padFrames; ++i)
            {
                double acc = 0.0;
                for (int k = 0; k < 48; ++k)
                    acc += g[(size_t) k] * ((double) x[i - k] + (double) x[i + 1 + k]);
                y[i] = (float) acc;
            }
        }

        setRegions ({ { 0, data.frames } });
        data.wholeFile = true;
        data.ready.store (true);
    }

    /** Resident regions [first, first + count), each with its padding. */
    void setRegions (const std::vector<std::pair<std::int64_t, std::int64_t>>& regions)
    {
        data.numRegions = (int) regions.size();
        data.wholeFile = regions.size() == 1 && regions[0].first == 0 && regions[0].second == data.frames;
        for (size_t i = 0; i < regions.size(); ++i)
        {
            auto& r = data.regions[i];
            r.first = regions[i].first;
            r.count = regions[i].second;
            for (size_t c = 0; c < 2; ++c)
            {
                const auto ch = std::min (c, file.size() - 1);
                r.even[c] = even[ch].data() + margin + r.first;
                r.odd[c] = odd[ch].data() + margin + r.first;
            }
        }
    }

    const stream::SampleData* sample() const noexcept { return &data; }
    std::int64_t frames() const noexcept { return data.frames; }
    int channels() const noexcept { return data.channels; }
    double rate() const noexcept { return data.fileRate; }
    const std::vector<float>& channel (int c) const { return file[(size_t) c]; }

    /** Plane E or O of channel c at frame f, for f in the padded range. */
    float planeE (int c, std::int64_t f) const { return even[(size_t) c][(size_t) (f + margin)]; }
    float planeO (int c, std::int64_t f) const { return odd[(size_t) c][(size_t) (f + margin)]; }

private:
    std::vector<std::vector<float>> file;
    std::array<std::vector<float>, 2> even, odd;
    stream::SampleData data;
};

/** A stream ring holding [lo, hi) of a TestSample, laid out as the loader lays it out (slots, mirrored guard). */
class TestRing
{
public:
    TestRing (const TestSample& s, std::int64_t frames, std::int64_t lo, std::int64_t hi)
    {
        ring.frames = frames;
        for (size_t c = 0; c < 2; ++c)
        {
            const auto ch = std::min<int> ((int) c, s.channels() - 1);
            even[c].assign ((size_t) (frames + stream::ringGuardFrames), 0.0f);
            odd[c].assign (even[c].size(), 0.0f);
            for (auto f = lo; f < hi; ++f)
            {
                const auto slot = (size_t) (f & (frames - 1));
                even[c][slot] = s.planeE (ch, f);
                odd[c][slot] = s.planeO (ch, f);
                if (slot < (size_t) stream::ringGuardFrames)
                {
                    even[c][slot + (size_t) frames] = even[c][slot];
                    odd[c][slot + (size_t) frames] = odd[c][slot];
                }
            }
            ring.even[c] = even[c].data();
            ring.odd[c] = odd[c].data();
        }

        ring.sample.store (s.sample());
        ring.firstFrame.store (lo);
        ring.stopFrame.store (hi);
        ring.lo.store (lo);
        ring.hi.store (hi);
        ring.state.store (stream::StreamRing::State::active);
    }

    stream::StreamRing* get() noexcept { return &ring; }

private:
    std::array<std::vector<float>, 2> even, odd;
    stream::StreamRing ring;
};

//==============================================================================
/** A sine of amplitude a at f Hz of a file at `rate`, as a float file. */
inline std::vector<float> sineFile (double f, double rate, std::int64_t frames, double a = 0.5, double phase = 0.3)
{
    std::vector<float> x ((size_t) frames);
    for (std::int64_t i = 0; i < frames; ++i)
        x[(size_t) i] = (float) (a * std::sin (2.0 * std::numbers::pi * f / rate * (double) i + phase));
    return x;
}

/** How the engine drives a voice: ticks on the absolute grid from sample 0, segments split at ticks, blocks and events. */
struct Drive
{
    std::function<double (std::int64_t)> ratioAtTick = [] (std::int64_t) { return 1.0; };
    int block = 64;
    std::int64_t releaseAt = -1;
    std::function<void (player::ZonePlayer&, std::int64_t)> atSample;      // called before each segment start
};

/** Renders `total` samples of an already started player into one vector per channel. */
inline std::vector<std::vector<float>> run (player::ZonePlayer& p, std::int64_t total, const Drive& d)
{
    const int chans = p.channels();
    std::vector<std::vector<float>> out ((size_t) chans, std::vector<float> ((size_t) total, 0.0f));
    std::int64_t n = 0;
    while (n < total)
    {
        if (n % player::tickSamples == 0)
            p.beginTick (d.ratioAtTick (n / player::tickSamples));
        if (n == d.releaseAt)
            p.release();
        if (d.atSample)
            d.atSample (p, n);

        auto end = std::min (total, (n / d.block + 1) * d.block);
        end = std::min (end, (n / player::tickSamples + 1) * player::tickSamples);
        if (d.releaseAt > n)
            end = std::min (end, d.releaseAt);

        std::array<float*, 2> ptrs {};
        for (int c = 0; c < chans; ++c)
            ptrs[(size_t) c] = out[(size_t) c].data() + n;
        p.render (ptrs.data(), (int) (end - n));
        n = end;
    }
    return out;
}

/** A started player on a whole-file zone. */
struct Voice
{
    player::ZonePlayer player;

    Voice (const player::KernelSet& k, const TestSample& s, player::PlayRegion region, Tier tier, double ratio,
           std::int64_t offset = 0, Pos fraction = 0, stream::StreamRing* ring = nullptr)
        : player (k)
    {
        player::StartParams params;
        params.view = stream::SampleView (s.sample(), ring);
        params.region = region;
        params.tier = tier;
        params.ratio = ratio;
        params.offset = offset;
        player.startAt (params, fraction);
    }
};

inline player::PlayRegion wholeRegion (const TestSample& s)
{
    player::PlayRegion r;
    r.start = 0;
    r.end = s.frames();
    return r;
}

/** One KernelSet per host rate, built once per test run. */
inline const player::KernelSet& kernelsFor (double hostRate)
{
    static std::vector<std::pair<double, std::unique_ptr<player::KernelSet>>> sets;
    for (auto& [rate, set] : sets)
        if (juce::exactlyEqual (rate, hostRate))
            return *set;
    auto set = std::make_unique<player::KernelSet>();
    set->prepare (hostRate);
    sets.emplace_back (hostRate, std::move (set));
    return *sets.back().second;
}

//==============================================================================
/** In-place radix-2 FFT in double. */
inline void fft (std::vector<std::complex<double>>& a)
{
    const auto n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        auto bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2.0 * std::numbers::pi / (double) len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> wk (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                wk *= w;
            }
        }
    }
}

inline double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 300; ++k)
    {
        term *= (x * 0.5 / k) * (x * 0.5 / k);
        sum += term;
        if (term < 1.0e-21 * sum)
            break;
    }
    return sum;
}

inline double toDb (double v) { return 20.0 * std::log10 (v + 1.0e-300); }

/** The top of the audio band, b = min (20 kHz, 0.4535 · hostRate) (NOTES.md, Conventions). */
inline double bandEdge (double hostRate) { return std::min (20000.0, 0.4535 * hostRate); }

/** The largest bin at or below b outside ±16 bins of fOut (when fOut is below Nyquist), dB re `amplitude`. */
inline double worstSpur (const std::vector<float>& y, double hostRate, double fOut, double amplitude = 0.5)
{
    const auto n = y.size();
    static std::vector<double> window;
    static double norm = 0.0;
    if (window.size() != n)
    {
        window.resize (n);
        norm = 0.0;
        const auto i0 = besselI0 (24.0);
        for (size_t i = 0; i < n; ++i)
        {
            const double r = 2.0 * (double) i / (double) (n - 1) - 1.0;
            window[i] = besselI0 (24.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0;
            norm += window[i];
        }
        norm *= 0.5;
    }

    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
        a[i] = { (double) y[i] * window[i], 0.0 };
    fft (a);

    const double binHz = hostRate / (double) n;
    const auto top = std::min (bandEdge (hostRate), hostRate / 2.0);
    const auto centre = fOut < hostRate / 2.0 ? (long) std::lround (fOut / binHz) : -1000;
    double worst = 0.0;
    for (size_t k = 0; k <= n / 2 && (double) k * binHz <= top; ++k)
        if (std::abs ((long) k - centre) > 16)
            worst = std::max (worst, std::abs (a[k]) / norm);
    return toDb (worst / amplitude);
}

/** The gain of the component at fOut in y (least squares at its exact frequency, t counted from `t0`), dB re `amplitude`. */
inline double fundamentalGain (const std::vector<float>& y, double hostRate, double fOut, std::int64_t t0, double amplitude = 0.5)
{
    const double w = 2.0 * std::numbers::pi * fOut / hostRate;
    double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0;
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double t = (double) (t0 + (std::int64_t) i);
        const double s = std::sin (w * t), c = std::cos (w * t);
        ss += s * s;
        sc += s * c;
        cc += c * c;
        ys += y[i] * s;
        yc += y[i] * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
    return toDb (std::hypot (a, b) / amplitude);
}

/** One steady-sine render of Gates 2 and 3: a file at fileRate holding a sine at fIn, played at `semitones` from frame 4096 + fraction. */
struct SineRender
{
    double ratio = 1.0, fOut = 0.0;
    std::vector<float> y;       // the samples after the settling ones
    std::int64_t settle = 1024;
};

inline SineRender renderSine (const player::KernelSet& k, Tier tier, double fileRate, double fIn, double semitones, double fraction,
                              std::int64_t samples, std::int64_t settle = 1024)
{
    SineRender r;
    const double s = std::pow (2.0, semitones / 12.0);
    r.ratio = s * fileRate / k.hostRate();
    r.fOut = fIn * s;
    r.settle = settle;
    const auto frames = (std::int64_t) ((double) (samples + settle) * r.ratio) + 4096 + 2048;
    TestSample file ({ sineFile (fIn, fileRate, frames) }, fileRate);
    Voice v (k, file, wholeRegion (file), tier, r.ratio, 4096, player::toPos (fraction));
    Drive d;
    const auto ratio = r.ratio;
    d.ratioAtTick = [ratio] (std::int64_t) { return ratio; };
    d.block = 512;
    auto out = run (v.player, samples + settle, d);
    r.y.assign (out[0].begin() + settle, out[0].end());
    return r;
}

/** The Gate 2 transposition list: −24 … +36 st, each non-zero one +3.7 cents, any above r = 8 replaced by the largest below it minus 3.7 cents. */
inline std::vector<double> gateTwoTranspositions (double fileRate, double hostRate, const std::vector<int>& steps)
{
    std::vector<double> out;
    for (const auto st : steps)
    {
        double v = st == 0 ? 0.0 : st + 0.037;
        if (std::pow (2.0, v / 12.0) * fileRate / hostRate > 8.0)
            v = 12.0 * std::log2 (8.0 * hostRate / fileRate) - 0.037;
        if (std::find_if (out.begin(), out.end(), [v] (double o) { return std::abs (o - v) < 1.0e-9; }) == out.end())
            out.push_back (v);
    }
    return out;
}

/** The sines of Gate 2: one at 0.45 · fileRate and `logCount` log-spaced from 20 Hz to it. */
inline std::vector<double> gateTwoSines (double fileRate, int logCount)
{
    std::vector<double> f { 0.45 * fileRate };
    for (int i = 0; i < logCount; ++i)
        f.push_back (20.0 * std::pow (0.45 * fileRate / 20.0, (double) i / (logCount - 1)));
    return f;
}

inline void printLoadAverage()
{
   #if defined (__unix__) || defined (__APPLE__)
    double load[3] {};
    if (getloadavg (load, 3) == 3)
        std::printf ("Load average %.2f, %.2f, %.2f (1, 5, 15 min)\n", load[0], load[1], load[2]);
   #endif
}

} // namespace agate::testing
