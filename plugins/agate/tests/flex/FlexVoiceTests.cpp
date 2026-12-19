// One Flex slot on Bungee (src/dsp/flex/NOTES.md, The Flex voice): the FIFO starts at the zone's start,
// Speed 1 is transparent, the output is the same whatever the read pattern, plane O is the loader's
// half-band of plane E, and nothing allocates on the audio thread.

#include "dsp/flex/FlexVoice.h"
#include "dsp/flex/RenderFlex.h"
#include "dsp/stream/HalfBand.h"

#include "common/testing/Allocations.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace agate;

namespace
{
    constexpr int tick = 16;

    struct Material
    {
        std::array<std::vector<float>, 2> e, o;
        stream::SampleData data;

        Material (std::int64_t frames, double rate, int channels, auto&& fill)
        {
            const auto n = (size_t) (frames + 2 * stream::padFrames);
            for (int c = 0; c < 2; ++c)
            {
                e[(size_t) c].assign (n, 0.0f);
                o[(size_t) c].assign (n, 0.0f);
            }
            for (std::int64_t f = 0; f < frames; ++f)
                for (int c = 0; c < channels; ++c)
                    e[(size_t) c][(size_t) (f + stream::padFrames)] = fill (f, c);

            data.fileRate = rate;
            data.channels = channels;
            data.frames = frames;
            data.numRegions = 1;
            data.wholeFile = true;
            auto& r = data.regions[0];
            r.first = 0;
            r.count = frames;
            r.even = { e[0].data() + stream::padFrames, e[1].data() + stream::padFrames };
            r.odd = { o[0].data() + stream::padFrames, o[1].data() + stream::padFrames };
            data.ready.store (true);
        }
    };

    /** A chord of partials and a little noise: tonal and broadband at once. */
    float chord (std::int64_t f, int c)
    {
        static std::mt19937 rng (3);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        const auto t = (double) f / 48000.0;
        double v = 0.0;
        for (const auto hz : { 110.0, 220.5, 331.0, 587.3, 1250.0, 3170.0 })
            v += 0.12 * std::sin (2.0 * std::numbers::pi * hz * t + (double) c);
        return (float) v + 0.002f * u (rng);
    }

    struct Out
    {
        std::array<std::vector<float>, 2> e, o;
    };

    /**
        Drives a slot as the voice's player would at ratio 1: each tick refills past the read point,
        copies the tick's frames from the FIFO and moves its trailing edge. `stride` ticks per call.
    */
    Out run (flex::FlexVoice& v, const flex::Start& s, std::int64_t frames, int stride)
    {
        Out out;
        for (int c = 0; c < s.source.sample()->channels; ++c)
        {
            out.e[(size_t) c].assign ((size_t) frames, 0.0f);
            out.o[(size_t) c].assign ((size_t) frames, 0.0f);
        }

        REQUIRE (v.start (s) == flex::Supply::enough);
        auto view = v.output();
        for (std::int64_t x = 0; x < frames; x += tick)
        {
            if ((x / tick) % stride == 0)
                REQUIRE (v.refill (x, 1.0, s.speed, 1.0, 0) == flex::Supply::enough);

            for (std::int64_t f = x; f < std::min (frames, x + tick); ++f)
            {
                stream::FrameRun r;
                REQUIRE (view.find (f, r));
                for (int c = 0; c < s.source.sample()->channels; ++c)
                {
                    out.e[(size_t) c][(size_t) f] = *r.evenAt (c, f);
                    out.o[(size_t) c][(size_t) f] = *r.oddAt (c, f);
                }
            }
            view.keep (x + tick - stream::padFrames, x + tick + stream::padFrames);
        }
        return out;
    }

    flex::Start startOf (const stream::SampleData& d, std::int64_t end, double speed = 1.0)
    {
        flex::Start s;
        s.source = { &d, nullptr };
        s.region.start = 0;
        s.region.end = end;
        s.speed = speed;
        return s;
    }

    double snrDb (const std::vector<float>& reference, const std::vector<float>& test, std::int64_t from, std::int64_t to)
    {
        double signal = 0.0, error = 0.0;
        for (auto f = from; f < to; ++f)
        {
            signal += (double) reference[(size_t) f] * reference[(size_t) f];
            const auto d = (double) test[(size_t) f] - reference[(size_t) f];
            error += d * d;
        }
        return 10.0 * std::log10 (signal / std::max (error, 1.0e-30));
    }
} // namespace

TEST_CASE ("Flex voice: Speed 1 at the root key is transparent at lag 0, both types", "[flex][voice]")
{
    constexpr std::int64_t frames = 48000;
    const Material m (frames, 48000.0, 2, chord);

    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
    {
        flex::FlexVoice v ({ type, 2, 48000.0 }, 0);
        const auto out = run (v, startOf (m.data, frames), frames, 1);

        // Away from the zone's ends, where the grains' windows see silence.
        const auto edge = 8 * flex::grainHop (type, 48000.0);
        for (int c = 0; c < 2; ++c)
        {
            std::vector<float> in (m.e[(size_t) c].begin() + stream::padFrames, m.e[(size_t) c].begin() + stream::padFrames + frames);
            const auto snr = snrDb (in, out.e[(size_t) c], edge, frames - edge);
            INFO ("type " << (int) type << ", channel " << c << ": SNR " << snr << " dB");
            CHECK (snr >= 50.0);
        }
    }
}

TEST_CASE ("Flex voice: the FIFO is the same whatever the refill pattern, plane O the loader's half-band", "[flex][voice]")
{
    constexpr std::int64_t frames = 30000;
    const Material m (frames, 48000.0, 2, chord);

    flex::FlexVoice a ({ engine::FlexType::rhythmic, 2, 48000.0 }, 3), b ({ engine::FlexType::rhythmic, 2, 48000.0 }, 3);
    const auto s = startOf (m.data, frames, 0.8);
    const auto every = run (a, s, frames, 1);
    const auto sparse = run (b, s, frames, 4);
    REQUIRE (every.e == sparse.e);
    REQUIRE (every.o == sparse.o);

    // Plane O of the whole output at once, as the loader makes a file's.
    const auto pad = stream::halfBand::margin;
    std::vector<float> e ((size_t) (frames + 2 * pad + stream::halfBand::block), 0.0f), o ((size_t) (frames + stream::halfBand::block));
    std::copy (every.e[0].begin(), every.e[0].end(), e.begin() + pad);
    stream::halfBand::computeOdd (e.data() + pad, o.data(), (int) frames - pad);
    for (std::int64_t f = 0; f < frames - 2 * pad; ++f)
        REQUIRE (juce::exactlyEqual (o[(size_t) f], every.o[0][(size_t) f]));
}

TEST_CASE ("Flex voice: a slot used before starts as a fresh one, both types", "[flex][voice]")
{
    // After a reset Bungee's first two output chunks still blend the grains of the slot's last note.
    constexpr std::int64_t frames = 24000;
    const Material m (frames, 48000.0, 2, chord);
    const Material other (frames, 48000.0, 2, [] (std::int64_t f, int c) { return 0.5f * (float) std::sin (0.031 * (double) f + c); });

    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
        for (const auto speed : { 1.0, 0.7 })
        {
            flex::FlexVoice fresh ({ type, 2, 48000.0 }, 2), used ({ type, 2, 48000.0 }, 2);
            (void) run (used, startOf (other.data, frames, 1.3), frames / 2, 1);
            used.stop();

            const auto a = run (fresh, startOf (m.data, frames, speed), frames, 1);
            const auto b = run (used, startOf (m.data, frames, speed), frames, 1);
            INFO ("type " << (int) type << ", Speed " << speed);
            CHECK (a.e == b.e);
            CHECK (a.o == b.o);
        }
}

TEST_CASE ("Flex voice: a note-on, grains and a Speed change allocate nothing", "[flex][voice][realtime]")
{
    constexpr std::int64_t frames = 20000;
    const Material m (frames, 44100.0, 1, chord);
    flex::FlexVoice v ({ engine::FlexType::tonal, 1, 44100.0 }, 5);
    auto s = startOf (m.data, frames);

    myzel::testing::CountAllocations counter;
    REQUIRE (v.start (s) == flex::Supply::enough);
    auto view = v.output();
    for (std::int64_t x = 0; x < frames; x += tick)
    {
        REQUIRE (v.refill (x, 1.3, x < frames / 2 ? 0.5 : 2.0, 1.0, 96) == flex::Supply::enough);
        view.keep (x + tick - stream::padFrames, x + tick + stream::padFrames);
    }
    v.release();
    v.stop();
    counter.stop();
    REQUIRE (counter.count() == 0);
}

TEST_CASE ("Render Flex: the stretched length is the zone's own, before the stretcher's tail", "[flex][render]")
{
    juce::AudioBuffer<float> audio (2, 24000);
    juce::Random rng (3);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (c, i, 0.3f * (rng.nextFloat() - 0.5f));

    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
        for (const auto speed : { 0.5, 1.0, 2.0 })
        {
            flex::RenderSettings s;
            s.type = type;
            s.speed = speed;
            std::int64_t stretched = 0;
            const auto r = flex::renderFlex (audio, 48000.0, s, &stretched);
            INFO ("type " << (int) type << ", speed " << speed);
            CHECK (std::abs ((double) stretched - 24000.0 / speed) <= 2.0);
            CHECK ((std::int64_t) r.getNumSamples() > stretched);
        }
}
