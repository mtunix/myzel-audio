// Is it still the scanned audio? The player's comparison on real voices: the committed excerpts, and with
// "[.corpus][player]" VCTK from the cache, for the figures in blocks/NOTES.md.

#include "PlayerRun.h"
#include "support/Corpus.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdio>
#include <numeric>

using namespace halite;
using namespace halite::testing;

namespace
{
    struct Voice
    {
        Samples audio;
        double rate = 48000.0;
        bool sung = false;          // one held vowel: its level says little
    };

    std::vector<Voice> excerpts()
    {
        std::vector<Voice> voices;
        for (const auto& entry : corpus::committedTier (juce::File (HALITE_TEST_DATA_DIR).getChildFile ("corpus")))
        {
            corpus::Recording r;
            juce::String error;
            REQUIRE (corpus::load (entry, r, error));
            voices.push_back ({ std::move (r.audio), r.sampleRate, entry.sung });
        }
        return voices;
    }

    std::vector<Voice> cachedVoices (int every)
    {
        std::vector<Voice> voices;
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        auto files = home.getChildFile (".cache/myzel/basalt-corpus/vctk").findChildFiles (juce::File::findFiles, true, "*mic2.flac");
        files.sort();
        juce::FlacAudioFormat flac;
        for (int i = 0; i < files.size(); i += every)
            if (const std::unique_ptr<juce::AudioFormatReader> reader { flac.createReaderFor (files[i].createInputStream().release(), true) })
            {
                juce::AudioBuffer<float> buffer (1, (int) reader->lengthInSamples);
                reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
                voices.push_back ({ { buffer.getReadPointer (0), buffer.getReadPointer (0) + buffer.getNumSamples() }, reader->sampleRate, false });
            }
        return voices;
    }

    /** A windowed sinc, 48 samples of the lower rate either side. */
    Samples resampled (const Samples& x, double from, double to)
    {
        const auto cutoff = 0.95 * std::min (1.0, to / from), reach = 48.0 / std::min (1.0, to / from);
        Samples y ((size_t) ((double) x.size() * to / from));
        for (size_t i = 0; i < y.size(); ++i)
        {
            const auto t = (double) i * from / to;
            auto sum = 0.0;
            for (auto k = std::max (0, (int) std::ceil (t - reach)); k <= std::min ((int) x.size() - 1, (int) (t + reach)); ++k)
            {
                const auto d = t - k, a = std::numbers::pi * cutoff * d;
                sum += x[(size_t) k] * cutoff * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * (0.5 + 0.5 * std::cos (std::numbers::pi * d / reach));
            }
            y[i] = (float) sum;
        }
        return y;
    }

    Samples withNoise (const Samples& x, double underDb)
    {
        myzel::testing::PortableRandom random (11);
        const auto rms = rmsOf (x) * std::pow (10.0, -underDb / 20.0);
        auto y = x;
        for (auto& v : y)
            v += (float) (rms * random.gaussian());
        return y;
    }

    struct Verdict
    {
        double noticed = -1.0;      // seconds from the start until the audio counted as changed; −1: never
        double held = 0.0;          // the share of the time after that it did
        double back = -1.0;         // seconds from `sameFrom` until it counted as the scanned audio again
    };

    /** The scan of `known` played with `heard`; from `sameFrom` seconds on, `heard` is the scanned audio again. */
    Verdict listen (const Voice& known, const Samples& heard, double rate, double sameFrom = -1.0)
    {
        const SongAudio scan { { known.audio }, 0 };
        const auto seconds = std::min ((double) known.audio.size() / known.rate, (double) heard.size() / rate);
        blocks::BlockPlayer player;
        player.prepare (rate);
        player.publish (planOf ({}, { scanned (scan, known.rate, 0.0, seconds, 7) }));

        Verdict v;
        auto changed = 0, after = 0;
        const auto n = (int) (seconds * rate) - 600;
        for (int i = 0; i + 256 <= n; i += 256)
        {
            player.beginBlock (true, true, {});
            if (i == 0)
                player.restart();
            const std::array<const float*, 1> in { heard.data() + i };
            player.input (in.data(), 1, 256, i);
            for (int h = 1; h <= 8; ++h)
            {
                dsp::DetectorFrame f;
                f.position = f.reductionPosition = i + h * 32;
                player.hop (f, 15);
            }
            const auto t = (i + 256) / rate;
            if (player.hasChanged() && v.noticed < 0.0)
                v.noticed = t;
            if (v.noticed >= 0.0 && (sameFrom < 0.0 || t < sameFrom))
            {
                ++after;
                changed += player.hasChanged() ? 1 : 0;
            }
            if (sameFrom >= 0.0 && t > sameFrom && v.back < 0.0 && ! player.hasChanged())
                v.back = t - sameFrom;
        }
        v.held = after > 0 ? (double) changed / after : 0.0;
        return v;
    }

    struct Case
    {
        const char* name;
        std::function<Verdict (const std::vector<Voice>&, size_t)> run;
        bool same;
    };

    Samples moved (const Samples& x, double seconds, double rate) { return delayed (x, samplesFor (seconds, rate)); }

    std::vector<Case> cases()
    {
        const auto same = [] (const char* name, std::function<Samples (const Voice&)> change)
        { return Case { name, [change] (const std::vector<Voice>& v, size_t i) { return listen (v[i], change (v[i]), v[i].rate); }, true }; };
        const auto at = [] (const char* name, double rate)
        { return Case { name, [rate] (const std::vector<Voice>& v, size_t i) { return listen (v[i], resampled (v[i].audio, v[i].rate, rate), rate); }, true }; };
        const auto later = [] (const char* name, double seconds)
        { return Case { name, [seconds] (const std::vector<Voice>& v, size_t i) { return listen (v[i], moved (v[i].audio, seconds, v[i].rate), v[i].rate); }, false }; };
        return {
            same ("the same", [] (const Voice& v) { return v.audio; }),
            same ("12 dB louder", [] (const Voice& v) { return scaled (v.audio, 3.98); }),
            same ("12 dB quieter", [] (const Voice& v) { return scaled (v.audio, 0.251); }),
            same ("noise 40 dB under it", [] (const Voice& v) { return withNoise (v.audio, 40.0); }),
            same ("noise 30 dB under it", [] (const Voice& v) { return withNoise (v.audio, 30.0); }),
            at ("at 44.1 kHz", 44100.0),
            at ("at 48 kHz", 48000.0),
            at ("at 96 kHz", 96000.0),
            { "other words", [] (const std::vector<Voice>& v, size_t i)
              {
                  const auto& other = v[(i + 1) % v.size()];
                  return listen (v[i], other.rate < v[i].rate || other.rate > v[i].rate ? resampled (other.audio, other.rate, v[i].rate) : other.audio, v[i].rate);
              }, false },
            later ("20 ms later", 0.02),
            later ("50 ms later", 0.05),
            later ("100 ms later", 0.1),
            later ("300 ms later", 0.3),
        };
    }

    double percentile (std::vector<double> v, double share)
    {
        if (v.empty())
            return -1.0;
        std::sort (v.begin(), v.end());
        return v[(size_t) (share * (double) (v.size() - 1) + 0.5)];
    }

    void report (const std::vector<Voice>& voices)
    {
        auto seconds = 0.0;
        for (const auto& v : voices)
            seconds += (double) v.audio.size() / v.rate;
        std::printf ("\n%d recordings, %.0f s. Noticed after (s, from the start): median, 95 %%, longest; held: the share of the time after\n", (int) voices.size(), seconds);
        for (const auto& c : cases())
        {
            std::vector<double> noticed, held;
            for (size_t i = 0; i < voices.size(); ++i)
                if (const auto v = c.run (voices, i); v.noticed >= 0.0)
                {
                    noticed.push_back (v.noticed);
                    held.push_back (v.held);
                }
            std::printf ("  %-22s %4d of %d   %5.2f %5.2f %5.2f   held %.3f, least %.3f\n", c.name, (int) noticed.size(), (int) voices.size(),
                         percentile (noticed, 0.5), percentile (noticed, 0.95), percentile (noticed, 1.0),
                         std::accumulate (held.begin(), held.end(), 0.0) / std::max<size_t> (1, held.size()), percentile (held, 0.0));
        }

        std::vector<double> back;
        for (size_t i = 0; i < voices.size(); ++i)
        {
            const auto& v = voices[i];
            const auto& other = voices[(i + 1) % voices.size()];
            const auto half = std::min (v.audio.size(), other.audio.size()) / 2;
            auto heard = v.audio;
            std::copy (other.audio.begin(), other.audio.begin() + (std::ptrdiff_t) half, heard.begin());
            if (const auto r = listen (v, heard, v.rate, (double) half / v.rate); r.noticed >= 0.0 && r.back >= 0.0)
                back.push_back (r.back);
        }
        std::printf ("  the scanned audio again: %d of %d after %.2f %.2f %.2f s\n", (int) back.size(), (int) voices.size(), percentile (back, 0.5),
                     percentile (back, 0.95), percentile (back, 1.0));
    }
}

TEST_CASE ("Player: the scanned audio is recognised at any gain, in light noise and at any rate, other words are not", "[player][changed]")
{
    const auto voices = excerpts();
    for (const auto& c : cases())
        for (size_t i = 0; i < voices.size(); ++i)
        {
            const auto v = c.run (voices, i);
            INFO (c.name << ", excerpt " << i << ": noticed after " << v.noticed << " s, held " << v.held);
            if (c.same)
                CHECK (v.noticed < 0.0);
            else if (! voices[i].sung)
                CHECK ((v.noticed >= 0.0 && v.noticed < 0.5));
        }
}

TEST_CASE ("Player: silence neither proves nor disproves", "[player][changed]")
{
    constexpr auto rate = 48000.0;
    const auto n = samplesFor (2.0, rate);
    const Voice silent { Samples ((size_t) n, 0.0f), rate, true };
    CHECK (listen (silent, silent.audio, rate).noticed < 0.0);
    CHECK (listen (silent, scaled (pinkNoise (n, 1.0, 5), 1.0e-5), rate).noticed < 0.0);

    // Once it is known to have changed, a pause does not take it back.
    const auto voices = excerpts();
    auto heard = voices[1].audio;
    const auto half = heard.size() / 2;
    auto known = voices[0];
    known.audio.resize (heard.size());
    std::fill (heard.begin() + (std::ptrdiff_t) half, heard.end(), 0.0f);
    std::fill (known.audio.begin() + (std::ptrdiff_t) half, known.audio.end(), 0.0f);
    const auto v = listen (known, heard, rate);
    CHECK (v.noticed >= 0.0);
    CHECK (v.held > 0.99);
}

TEST_CASE ("Player: changed audio hands over to the live detector and a start trusts the scan again", "[player][changed]")
{
    const auto voices = excerpts();
    const auto rate = voices[0].rate;
    const SongAudio scan { { voices[0].audio, voices[0].audio }, 0 }, song { { voices[1].audio, voices[1].audio }, 0 };
    const auto seconds = std::floor (20.0 * (double) std::min (voices[0].audio.size(), voices[1].audio.size()) / rate) / 20.0;
    const auto n = (int) (seconds * rate);

    Host live (rate);
    live.settings.blocksOn = false;
    live.settings.shape = Shape::wide;
    const auto expected = live.play (song, n);

    Host host (rate);
    host.sizes = { 64 };
    auto& player = host.chain.blockPlayer();
    player.publish (planOf ({}, { scanned (scan, rate, 0.0, seconds) }));
    auto givenUp = -1;
    host.beforeBlock = [&] (std::int64_t p)
    {
        if (givenUp < 0 && player.hasChanged() && player.following() <= 0.0f)
            givenUp = (int) p;
    };
    const auto out = host.play (song, n);
    REQUIRE (givenUp > 0);
    CHECK (givenUp < n / 2);
    const auto from = givenUp + host.latency();
    CHECK (std::memcmp (out[0].data() + from, expected[0].data() + from, (size_t) (n - from) * sizeof (float)) == 0);

    host.position = 0;
    host.beforeBlock = {};
    host.play (song, 1024);
    CHECK (player.following() >= 1.0f);
    CHECK_FALSE (player.hasChanged());
}

TEST_CASE ("Player: the comparison on the excerpts", "[.report]") { report (excerpts()); }

TEST_CASE ("Player: the comparison on VCTK", "[.corpus][player]")
{
    const auto voices = cachedVoices (13);
    if (voices.empty())
        SKIP ("no VCTK in ~/.cache/myzel/basalt-corpus");
    report (voices);
}
