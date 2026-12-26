// Flex through the engine (src/dsp/flex/NOTES.md, Gates): Flex off leaves a zone bit-identical (Gate 1),
// a Flex voice renders the same at every block size (Gate 7), Render Flex equals the live voice to the
// bit, the Flex cap steals among Flex voices, Speed and Follow tempo move the voice's end, and a
// note-on, grains, a Speed change, a steal and a release allocate nothing.

#include "support/EngineRig.h"

#include "dsp/flex/RenderFlex.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

using namespace agate;
using namespace agate::measure;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int rootKey = 60;

    /** Partials and decaying bursts every 6 000 frames: tonal and transient at once. */
    juce::AudioBuffer<float> material (int frames, int channels)
    {
        juce::Random rng (11);
        juce::AudioBuffer<float> b (channels, frames);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < frames; ++i)
            {
                const auto t = (double) i / rate;
                auto v = 0.2 * std::sin (2.0 * std::numbers::pi * 220.0 * t + c) + 0.1 * std::sin (2.0 * std::numbers::pi * 1330.0 * t);
                v += 0.4 * std::exp (-(double) (i % 6000) / 300.0) * (rng.nextDouble() - 0.5);
                b.setSample (c, i, (float) v);
            }
        return b;
    }

    engine::Instrument instrumentOf (const juce::File& path, std::optional<engine::FlexSettings> flex)
    {
        auto i = bareInstrument();
        i.samples.push_back (sampleOf ("s00000001", path));
        auto z = wholeZone ("z00000001", "s00000001", rootKey);
        z.flex = std::move (flex);
        i.groups[0].zones.push_back (z);
        return i;
    }

    engine::FlexSettings flexOn (engine::FlexType type, float speed)
    {
        engine::FlexSettings f;
        f.enabled = true;
        f.type = type;
        f.speed = speed;
        return f;
    }

    bool same (const Rendered& a, const Rendered& b)
    {
        for (int ch = 0; ch < 2; ++ch)
            if (a.channels[(size_t) ch] != b.channels[(size_t) ch])
                return false;
        return true;
    }

    std::int64_t lastAudible (const Rendered& r)
    {
        for (auto i = r.frames - 1; i >= 0; --i)
            if (std::abs (r.main (0)[(size_t) i]) > 1.0e-4f)
                return i;
        return -1;
    }
} // namespace

TEST_CASE ("Flex: a zone with Flex off renders bit-identical to one without Flex", "[flex][integration][identity]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (20000, 2), rate);
    RigSetup setup;
    setup.readers = files.source();

    EngineRig plain (setup), off (setup);
    REQUIRE (plain.load (instrumentOf (path, std::nullopt)));
    auto disabled = flexOn (engine::FlexType::tonal, 2.0f);
    disabled.enabled = false;
    REQUIRE (off.load (instrumentOf (path, disabled)));

    const auto a = plain.render ({ events::on (0, rootKey) }, 22000);
    const auto b = off.render ({ events::on (0, rootKey) }, 22000);
    REQUIRE (same (a, b));
    REQUIRE (off.telemetry().memoryBytes.load() == plain.telemetry().memoryBytes.load());
}

TEST_CASE ("Flex: Render Flex equals the live voice to the bit at the root key", "[flex][integration][render]")
{
    const auto audio = material (24000, 2);
    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
    {
        flex::RenderSettings settings;
        settings.type = type;
        settings.speed = 0.75;
        const auto rendered = flex::renderFlex (audio, rate, settings);
        REQUIRE (rendered.getNumSamples() > 32000);

        MemoryFiles files;
        const auto path = files.add ("m", audio, rate);
        const auto renderedPath = files.add ("r", rendered, rate);
        RigSetup setup;
        setup.readers = files.source();

        EngineRig live (setup), played (setup);
        REQUIRE (live.load (instrumentOf (path, flexOn (type, 0.75f))));

        auto withRender = instrumentOf (path, flexOn (type, 0.75f));
        withRender.samples.push_back (sampleOf ("s00000002", renderedPath));
        withRender.groups[0].zones[0].flex->renderedSampleId = "s00000002";
        REQUIRE (played.load (withRender));

        const auto frames = (std::int64_t) rendered.getNumSamples() + 4000;
        const auto a = live.render ({ events::on (0, rootKey) }, frames);
        const auto b = played.render ({ events::on (0, rootKey) }, frames);
        INFO ("type " << (int) type);
        REQUIRE (lastAudible (a) > 30000);
        REQUIRE (same (a, b));

        // The rendered file is what plays: the same file at half level plays at half level.
        auto quieter = rendered;
        quieter.applyGain (0.5f);
        const auto quieterPath = files.add ("q", quieter, rate);
        auto withQuieter = withRender;
        withQuieter.samples.back() = sampleOf ("s00000002", quieterPath);
        EngineRig half (setup);
        REQUIRE (half.load (withQuieter));
        const auto c = half.render ({ events::on (0, rootKey) }, frames);
        for (const auto j : { 5000, 20000, 30000 })
            REQUIRE (std::abs (c.main (0)[(size_t) j] - 0.5f * a.main (0)[(size_t) j]) < 1.0e-6f);
    }
}

TEST_CASE ("Flex: a rendered zone scales its loop by the stretched zone, not the stretcher's tail", "[flex][integration][render]")
{
    // A zone at Speed 0.5 rendered: the stretched zone is twice as long, then the tail.
    constexpr int original = 24000, stretched = 48000, tail = 2048;
    const auto rendered = material (stretched + tail, 1);
    MemoryFiles files;
    const auto path = files.add ("m", material (original, 1), rate);
    const auto renderedPath = files.add ("r", rendered, rate);
    RigSetup setup;
    setup.readers = files.source();

    auto instrument = instrumentOf (path, flexOn (engine::FlexType::rhythmic, 0.5f));
    instrument.samples.push_back (sampleOf ("s00000002", renderedPath));
    auto& zone = instrument.groups[0].zones[0];
    zone.flex->renderedSampleId = "s00000002";
    zone.flex->renderedLength = stretched;
    zone.loop.mode = engine::LoopMode::forward;
    zone.loop.start = original / 2;
    zone.loop.end = original;

    // The same file as a plain zone looped on [24 000, 48 000): what the rendered zone must play.
    auto plainLoop = bareInstrument();
    plainLoop.samples.push_back (sampleOf ("s00000002", renderedPath));
    auto expected = wholeZone ("z00000001", "s00000002", rootKey);
    expected.loop.mode = engine::LoopMode::forward;
    expected.loop.start = stretched / 2;
    expected.loop.end = stretched;
    plainLoop.groups[0].zones.push_back (expected);

    EngineRig a (setup), b (setup);
    REQUIRE (a.load (instrument));
    REQUIRE (b.load (plainLoop));
    const auto frames = stretched + 30000;
    const auto played = a.render ({ events::on (0, rootKey) }, frames);
    const auto reference = b.render ({ events::on (0, rootKey) }, frames);
    REQUIRE (lastAudible (reference) > stretched + 20000);
    REQUIRE (same (played, reference));
}

TEST_CASE ("Flex: a Flex voice renders the same at blocks 1, 7, 64, 512 and seeded random sizes", "[flex][integration][determinism]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (30000, 2), rate);
    RigSetup setup;
    setup.readers = files.source();

    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
    {
        auto instrument = instrumentOf (path, flexOn (type, 0.8f));
        engine::MatrixSlot lfo;
        lfo.source.source = engine::ModSource::lfo1;
        lfo.target = engine::ModTarget::flexSpeed;
        lfo.amount = 0.5f;
        instrument.matrix.push_back (lfo);

        std::vector<Rendered> renders;
        const std::vector<engine::Event> script { events::on (0, rootKey + 7), events::on (3001, rootKey - 5), events::off (20000, rootKey + 7) };
        for (const auto block : { 1, 7, 64, 512 })
        {
            EngineRig rig (setup);
            REQUIRE (rig.load (instrument));
            renders.push_back (rig.render (script, 40000, { block }));
        }

        // Seeded random block sizes, as Gate 7 cuts them.
        for (const auto seed : { 3u, 17u })
        {
            EngineRig rig (setup);
            REQUIRE (rig.load (instrument));
            renders.push_back (rig.render (script, 40000, { 512, seed, false }));
        }

        INFO ("type " << (int) type);
        REQUIRE (lastAudible (renders[0]) > 20000);
        for (size_t i = 1; i < renders.size(); ++i)
            REQUIRE (same (renders[0], renders[i]));
    }
}

TEST_CASE ("Flex: Speed and Follow tempo set how long the zone lasts", "[flex][integration][speed]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (24000, 1), rate);
    RigSetup setup;
    setup.readers = files.source();

    auto lengthAt = [&] (float speed, bool follow, double hostTempo)
    {
        auto f = flexOn (engine::FlexType::rhythmic, speed);
        f.mode = follow ? engine::FlexMode::followTempo : engine::FlexMode::keepSpeed;
        f.tempo = 100.0;
        EngineRig rig (setup);
        REQUIRE (rig.load (instrumentOf (path, f)));
        rig.context.transport.hasTempo = hostTempo > 0.0;
        rig.context.transport.tempoBpm = hostTempo;
        return lastAudible (rig.render ({ events::on (0, rootKey) }, 120000));
    };

    // The last burst starts at 18 000 and decays over a few hundred frames.
    const auto at1 = lengthAt (1.0f, false, 0.0);
    REQUIRE (std::abs (at1 - 24000) < 1500);
    REQUIRE (std::abs (lengthAt (0.5f, false, 0.0) - 48000) < 3000);
    REQUIRE (std::abs (lengthAt (2.0f, false, 0.0) - 12000) < 1000);
    REQUIRE (std::abs (lengthAt (1.0f, true, 200.0) - 12000) < 1000);
    REQUIRE (lengthAt (1.0f, true, 0.0) == at1);
}

TEST_CASE ("Flex: the Flex cap steals among Flex voices, and nothing allocates", "[flex][integration][realtime]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (48000, 2), rate);
    RigSetup setup;
    setup.readers = files.source();

    auto instrument = instrumentOf (path, flexOn (engine::FlexType::tonal, 1.0f));
    instrument.voice.flexPolyphony = 2;
    engine::MatrixSlot wheel;
    wheel.source.source = engine::ModSource::modWheel;
    wheel.target = engine::ModTarget::flexSpeed;
    wheel.amount = 2.0f;
    instrument.matrix.push_back (wheel);

    EngineRig rig (setup);
    REQUIRE (rig.load (instrument));
    rig.render ({}, 512);

    const auto r = rig.render ({ events::on (0, 60), events::on (1000, 64), events::on (2000, 67), events::cc (5000, 1, 127),
                                 events::cc (9000, 1, 0), events::off (12000, 64), events::off (12000, 67), events::on (15000, 72) },
                               30000);
    REQUIRE (r.allocations == 0);

    int flexSteals = 0, starts = 0;
    for (const auto& e : r.voiceEvents)
    {
        if (e.reason == engine::VoiceEvent::Reason::flexLimit)
            ++flexSteals;
        if (e.kind == engine::VoiceEvent::Kind::start)
            ++starts;
    }
    REQUIRE (starts == 4);
    REQUIRE (flexSteals >= 1);
}

TEST_CASE ("Flex: a streaming zone renders as the resident one, forward and reversed", "[flex][integration][stream]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (96000, 2), rate);

    for (const auto reverse : { false, true })
        for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
        {
            auto instrument = instrumentOf (path, flexOn (type, 1.25f));
            instrument.groups[0].zones[0].reverse = reverse;

            std::vector<Rendered> renders;
            std::vector<std::uint32_t> underruns;
            for (const auto streaming : { false, true })
            {
                RigSetup setup;
                setup.readers = files.source();
                setup.streaming.loadIntoRam = ! streaming;
                setup.streaming.preloadFrames = 4096;
                EngineRig rig (setup);
                REQUIRE (rig.load (instrument));
                renders.push_back (rig.render ({ events::on (0, rootKey + 3) }, 90000, { 128 }));
                underruns.push_back (rig.telemetry().underruns.load());
            }

            INFO ("type " << (int) type << ", reverse " << reverse);
            REQUIRE (underruns[1] == 0);
            REQUIRE (lastAudible (renders[0]) > 60000);
            REQUIRE (same (renders[0], renders[1]));
        }
}

TEST_CASE ("Flex: a looped streaming zone released to play to its end runs out as the resident one", "[flex][integration][stream]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (120000, 2), rate);

    auto instrument = instrumentOf (path, flexOn (engine::FlexType::rhythmic, 0.8f));
    auto& z = instrument.groups[0].zones[0];
    z.loop.mode = engine::LoopMode::forward;
    z.loop.start = 20000;
    z.loop.end = 30000;
    z.loop.crossfade = 2000;
    z.loop.playToEndOnRelease = true;

    std::vector<Rendered> renders;
    for (const auto streaming : { false, true })
    {
        RigSetup setup;
        setup.readers = files.source();
        setup.streaming.loadIntoRam = ! streaming;
        setup.streaming.preloadFrames = 4096;
        EngineRig rig (setup);
        REQUIRE (rig.load (instrument));
        rig.context.parameters.ampRelease = 20.0f;
        renders.push_back (rig.render ({ events::on (0, rootKey), events::off (60000, rootKey) }, 260000, { 256 }));
        REQUIRE (rig.telemetry().underruns.load() == 0);
    }

    // After the release the timeline leaves at the next loop end and plays to the file's end: about (120 000 − 30 000) / 0.8 more frames.
    REQUIRE (lastAudible (renders[0]) > 60000 + 100000);
    REQUIRE (same (renders[0], renders[1]));
}

TEST_CASE ("Flex: the polyphony cap steals in the plain order, a Flex voice first within a rank", "[flex][integration][steal]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (5 * 48000, 2), rate);
    RigSetup setup;
    setup.readers = files.source();

    auto instrument = bareInstrument();
    instrument.samples.push_back (sampleOf ("s00000001", path));
    auto plain = wholeZone ("z00000001", "s00000001", 60);
    plain.keyLo = 0;
    plain.keyHi = 63;
    auto flexZone = wholeZone ("z00000002", "s00000001", 72);
    flexZone.keyLo = 64;
    flexZone.keyHi = 127;
    flexZone.flex = flexOn (engine::FlexType::rhythmic, 1.0f);
    instrument.groups[0].zones = { plain, flexZone };
    instrument.voice.polyphony = 2;

    auto stolenKey = [&] (const std::vector<engine::Event>& script)
    {
        EngineRig rig (setup);
        REQUIRE (rig.load (instrument));
        rig.render ({}, 512);
        const auto r = rig.render (script, 24000, { 128 });
        int key = -1;
        for (const auto& e : r.voiceEvents)
            if (e.kind == engine::VoiceEvent::Kind::kill && e.reason == engine::VoiceEvent::Reason::steal)
                key = e.key;
        return key;
    };

    // A released plain voice goes before a young held Flex voice.
    CHECK (stolenKey ({ events::on (0, 50), events::off (4800, 50), events::on (9600, 80), events::on (10000, 52) }) == 50);

    // Two held voices past 50 ms: the Flex voice goes first, though the plain one is older.
    CHECK (stolenKey ({ events::on (0, 50), events::on (4800, 80), events::on (12000, 52) }) == 80);
}

namespace
{
    /** Flex slots that count how the voice's source asks for plane O, and with `force` always ask for it. */
    struct PlaneO
    {
        bool force = false;
        std::atomic<int> without { 0 }, withAfterWithout { 0 };
    };

    class PlaneOVoice final : public flex::Voice
    {
    public:
        PlaneOVoice (flex::Voice& v, PlaneO& p) : inner (&v), planes (&p) {}

        stream::SampleView output() const noexcept override { return inner->output(); }
        flex::Supply start (const flex::Start& s) noexcept override { lastWithout = false; return inner->start (s); }
        flex::Supply refill (std::int64_t readFrame, double ratio, double speed, double pitch, int fadeSamples, bool planeO) noexcept override
        {
            if (! planeO)
                ++planes->without;
            else if (lastWithout)
                ++planes->withAfterWithout;
            lastWithout = ! planeO;
            return inner->refill (readFrame, ratio, speed, pitch, fadeSamples, planeO || planes->force);
        }
        flex::Want wanted() const noexcept override { return inner->wanted(); }
        void setLoop (const player::LoopSpec& l) noexcept override { inner->setLoop (l); }
        void release() noexcept override { inner->release(); }
        bool finished (std::int64_t readFrame) const noexcept override { return inner->finished (readFrame); }
        player::Pos filePosition (player::Pos p) const noexcept override { return inner->filePosition (p); }
        void stop() noexcept override { inner->stop(); }
        int index() const noexcept override { return inner->index(); }

        flex::Voice* inner;

    private:
        PlaneO* planes;
        bool lastWithout = false;
    };

    class PlaneOPool final : public flex::Pool
    {
    public:
        PlaneOPool (std::shared_ptr<flex::Pool> p, PlaneO& counts) : inner (std::move (p)), planes (&counts) { slots.reserve (64); }

        flex::Voice* acquire (const flex::Config& c) noexcept override
        {
            auto* v = inner->acquire (c);
            if (v == nullptr)
                return nullptr;
            for (auto& s : slots)
                if (s.inner == v)
                    return &s;
            if (slots.size() == slots.capacity())
                return nullptr;
            return &slots.emplace_back (*v, *planes);
        }

        void release (flex::Voice* v) noexcept override { inner->release (static_cast<PlaneOVoice*> (v)->inner); }
        int slotsPerConfig() const noexcept override { return inner->slotsPerConfig(); }
        std::int64_t memoryBytes() const noexcept override { return inner->memoryBytes(); }

        std::shared_ptr<flex::Pool> inner;

    private:
        std::vector<PlaneOVoice> slots;
        PlaneO* planes = nullptr;
    };

    class PlaneOFactory final : public flex::Factory
    {
    public:
        explicit PlaneOFactory (PlaneO& counts) : planes (counts) {}

        std::shared_ptr<flex::Pool> makePool (std::span<const flex::Config> configs, int slots, std::shared_ptr<flex::Pool> previous) override
        {
            auto* last = dynamic_cast<PlaneOPool*> (previous.get());
            auto pool = inner->makePool (configs, slots, last != nullptr ? last->inner : nullptr);
            if (pool == nullptr)
                return nullptr;
            if (last != nullptr && last->inner == pool)
                return previous;
            return std::make_shared<PlaneOPool> (std::move (pool), planes);
        }

    private:
        std::unique_ptr<flex::Factory> inner = flex::makeFactory();
        PlaneO& planes;
    };
} // namespace

TEST_CASE ("Flex: a voice leaving the copy path mid-note renders as one that made plane O all along", "[flex][integration][planeo]")
{
    MemoryFiles files;
    const auto path = files.add ("m", material (60000, 2), rate);

    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
    {
        // At the root, a bend to +1 st (half the default 2 st range) after a few blocks, back to the root, a release.
        const std::vector<engine::Event> script { events::on (0, rootKey), events::bend (4096, 0.5f), events::bend (12000, 0.0f),
                                                  events::bend (20000, -0.25f), events::bend (26000, 0.0f), events::off (36000, rootKey) };
        auto renderWith = [&] (PlaneO& planes)
        {
            RigSetup setup;
            setup.readers = files.source();
            setup.flexFactory = [&planes] { return std::make_unique<PlaneOFactory> (planes); };
            EngineRig rig (setup);
            REQUIRE (rig.load (instrumentOf (path, flexOn (type, 0.8f))));
            return rig.render (script, 48000, { 128 });
        };

        PlaneO lazy, always;
        always.force = true;
        const auto a = renderWith (lazy);
        const auto b = renderWith (always);

        INFO ("type " << (int) type << "; ticks without plane O " << lazy.without.load() << ", plane O wanted again " << lazy.withAfterWithout.load());
        REQUIRE (lazy.without.load() > 0);
        REQUIRE (lazy.withAfterWithout.load() > 0);
        REQUIRE (lastAudible (a) > 30000);
        REQUIRE (same (a, b));
    }
}

TEST_CASE ("Flex: a zone whose file's rate the stretcher cannot work at plays without Flex", "[flex][integration][rates]")
{
    // The header's rate is only a number: the frames are the same, so a low one plays slowly and a high one fast.
    const auto audio = material (30000, 2);
    for (const auto type : { engine::FlexType::rhythmic, engine::FlexType::tonal })
        for (const auto fileRate : { 1.0, 400.0, 1023.0, 1024.0, 768000.0, 100.0e6 })
        {
            INFO ("type " << (int) type << ", " << fileRate << " Hz");
            MemoryFiles files;
            const auto path = files.add ("m", audio, fileRate);
            RigSetup setup;
            setup.readers = files.source();

            EngineRig plain (setup), stretched (setup);
            REQUIRE (plain.load (instrumentOf (path, std::nullopt)));
            REQUIRE (stretched.load (instrumentOf (path, flexOn (type, 0.5f))));

            const auto a = plain.render ({ events::on (0, rootKey) }, 6000);
            const auto b = stretched.render ({ events::on (0, rootKey) }, 6000);
            REQUIRE (std::all_of (b.main (0).begin(), b.main (0).end(), [] (float v) { return std::isfinite (v); }));
            CHECK (same (a, b) == (fileRate < 1024.0 || fileRate > 1.0e6));
        }
}

TEST_CASE ("Bad samples: NaN, infinity and huge values in a file never reach the output", "[flex][integration][badsamples]")
{
    const auto clean = material (60000, 2);
    for (const auto bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), 3.0e38f })
    {
        auto broken = clean, silenced = clean;
        // Runs of alternating signs: a lone huge value stays finite, a run overflows in the interpolation.
        for (const auto at : { 1000, 20000, 41000 })
            for (int i = 0; i < 40; ++i)
            {
                broken.setSample (0, at + i, (i & 1) != 0 ? bad : -bad);
                silenced.setSample (0, at + i, 0.0f);
            }

        for (const auto streamed : { false, true })
            for (const auto flex : { false, true })
            {
                INFO ("value " << bad << ", streamed " << streamed << ", Flex " << flex);
                const auto play = [&] (const juce::AudioBuffer<float>& audio)
                {
                    MemoryFiles files;
                    const auto path = files.add ("m", audio, rate);
                    RigSetup setup;
                    setup.readers = files.source();
                    if (streamed)
                    {
                        setup.streaming.loadIntoRam = false;
                        setup.streaming.preloadFrames = 8192;
                    }
                    auto i = instrumentOf (path, flex ? std::optional (flexOn (engine::FlexType::rhythmic, 1.0f)) : std::nullopt);
                    auto& loop = i.groups[0].zones[0].loop;
                    loop.mode = engine::LoopMode::forward;
                    loop.start = 18000;
                    loop.end = 50000;
                    loop.crossfade = 500;
                    i.voice.filters[0].mode = engine::FilterMode::lowpass;
                    i.voice.filters[0].slope24 = true;
                    EngineRig rig (setup);
                    REQUIRE (rig.load (i));
                    return rig.render ({ events::on (0, rootKey) }, 120000);
                };
                const auto a = play (broken), b = play (silenced);
                for (int ch = 0; ch < 2; ++ch)
                    CHECK (std::all_of (a.main (ch).begin(), a.main (ch).end(), [] (float v) { return std::isfinite (v); }));
                CHECK (same (a, b));
            }
    }
}
