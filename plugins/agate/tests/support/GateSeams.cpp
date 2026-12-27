// Gate 5 through the engine (src/dsp/player/NOTES.md, Gates; ../engine/NOTES.md, Gates).
//
// Periodic material: a cosine of period 96 frames tiled exactly (48 kHz), a looped zone against the
// same zone unlooped, Standard, High and Render, r = 0.5 … 7.9: forward X = 0 to the bit, forward
// with a 240-frame equal-gain crossfade ≤ −130 dB, alternate (a peak to a trough) ≤ −115 dB, the
// largest difference re 0.5. The engine starts a zone at a whole frame, so the player's fractional
// start (0.37) stays in AgateTests_player.
//
// Real loops: the committed VSCO excerpts with the rank-0 loops of the analysis prototype
// (../analysis/NOTES.md, Tests), on a 44.1 kHz host (r = 1 is the copy path), r = 0.5, 0.97, 1,
// 1.5, 2.71, 4.3, Standard and High; X = 0, the loop's own correlated crossfade, and that crossfade
// under modulation (LFO 1 → pitch ±1 st at 5 Hz; LFO 2 → loop position ±0.1 loop lengths at
// 0.3 Hz and LFO 3 → loop length ×2^±0.1 at 0.2 Hz, both from a quarter cycle, so the first seams
// already see their full depth). The seams are the output samples where the voice's position (the
// engine's telemetry, read after every one-sample block) steps back; the analysis seam metrics run
// on the mono output over the passes between three seams, the worse pair kept.
//
// The bound of an own crossfade, modulated or not, is the same passes baked into a file and played without a
// loop (Settled 46, 107). For the modulated ones a player in the engine's place logs every pass it took: where
// it ended, where it landed and its crossfade.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"
#include "support/ProcessorRig.h"

#include "dsp/player/ZonePlayer.h"

#include <numbers>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "seams";
    constexpr int rootKey = 60;

    const char* tierName (player::Tier t)
    {
        static const char* names[] { "Draft", "Standard", "High", "Render" };
        return names[(int) t];
    }

    void setTier (EngineRig& rig, player::Tier tier)
    {
        rig.context.parameters.quality = tier == player::Tier::render ? player::Tier::standard : tier;
        rig.context.offline = tier == player::Tier::render;
    }

    /** The key and Tune that play ratio r at a zone rooted at rootKey, file rate = host rate. */
    std::pair<int, float> keyFor (double r)
    {
        const auto v = 12.0 * std::log2 (r);
        return { rootKey + (int) std::lround (v), (float) (v - std::round (v)) };
    }

    //==========================================================================
    constexpr std::int64_t period = 96, loopAt = 9600, periodicFrames = 800000;

    /** Main L; lastFrame, when given, the voice's position after the render (the engine's telemetry). */
    std::vector<float> renderPeriodic (EngineRig& rig, const juce::File& path, player::Tier tier, double r, const engine::LoopSettings& loop,
                                       std::int64_t total, std::int64_t* lastFrame = nullptr)
    {
        auto in = bareInstrument();
        in.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", rootKey);
        zone.loop = loop;
        in.groups[0].zones.push_back (zone);
        rig.load (in);

        rig.engine().reset();
        setTier (rig, tier);
        const auto [key, tune] = keyFor (r);
        rig.context.parameters.tune = tune;
        auto out = rig.render ({ events::on (0, key) }, total, { 256, 0u, false }).main (0);

        if (lastFrame != nullptr)
        {
            *lastFrame = -1;
            for (const auto& voice : rig.telemetry().voices)
                if (const auto packed = voice.zoneAndFrame.load(); engine::VoiceTelemetry::zoneOf (packed) != engine::noHandle)
                    *lastFrame = engine::VoiceTelemetry::frameOf (packed);
        }
        return out;
    }

    double largestDifference (const std::vector<float>& a, const std::vector<float>& b, long* differing)
    {
        double worst = 0.0;
        *differing = 0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
        {
            const auto d = std::abs ((double) a[i] - (double) b[i]);
            worst = std::max (worst, d);
            *differing += d > 0.0 ? 1 : 0;
        }
        return worst;
    }

    std::vector<Row> periodicRows (player::Tier tier, double r)
    {
        MemoryFiles files;
        juce::AudioBuffer<float> x (1, (int) periodicFrames);
        for (std::int64_t i = 0; i < periodicFrames; ++i)
            x.setSample (0, (int) i, (float) (0.5 * std::cos (2.0 * std::numbers::pi * (double) (((i - loopAt) % period + period) % period) / (double) period)));
        const auto path = files.add ("periodic", x, 48000.0);

        RigSetup setup;
        setup.hostRate = 48000.0;
        setup.readers = files.source();
        EngineRig rig (setup);

        constexpr std::int64_t total = 40000;
        const auto reference = renderPeriodic (rig, path, tier, r, {}, total);

        engine::LoopSettings forward;
        forward.mode = engine::LoopMode::forward;
        forward.start = loopAt;
        forward.end = loopAt + 5 * period;
        std::int64_t hardEnd = -1;
        const auto hard = renderPeriodic (rig, path, tier, r, forward, total, &hardEnd);
        forward.crossfade = 240;
        const auto faded = renderPeriodic (rig, path, tier, r, forward, total);

        engine::LoopSettings alternate;
        alternate.mode = engine::LoopMode::alternate;
        alternate.start = loopAt;
        alternate.end = loopAt + 4 * period + period / 2 + 1;      // the last frame at a trough
        const auto turned = renderPeriodic (rig, path, tier, r, alternate, total);

        const auto group = kit::format ("periodic, %s", tierName (tier));
        const auto inf = std::numeric_limits<double>::infinity();
        std::vector<Row> rows;
        long n = 0;
        const auto dHard = largestDifference (hard, reference, &n);
        rows.push_back (kit::gated (gate, group, kit::format ("r %.2f, forward X = 0: samples differing", r), (double) n, 0.0, 0.0, 0.0, "",
                                    n == 0 ? "bit-exact" : kit::format ("largest %.1f dB", kit::toDb (dHard / 0.5))));
        const auto dFaded = largestDifference (faded, reference, &n);
        rows.push_back (kit::gated (gate, group, kit::format ("r %.2f, forward X = 240 equal gain", r), kit::toDb (dFaded / 0.5), -130.0, -inf, -130.0, "dB"));
        const auto dTurned = largestDifference (turned, reference, &n);
        rows.push_back (kit::gated (gate, group, kit::format ("r %.2f, alternate, a peak to a trough", r), kit::toDb (dTurned / 0.5), -115.0, -inf, -115.0, "dB",
                                    n == 0 ? "bit-exact" : ""));

        // Guards the comparison against a loop that never engaged: unlooped, the voice ends 40 000·r frames on,
        // far past the loop; looped, it is inside the loop when the render ends. And the reference must sound.
        const auto inLoop = hardEnd >= forward.start && hardEnd < forward.end;
        if (! inLoop)
            rows.push_back (kit::gated (gate, group, kit::format ("r %.2f, forward X = 0: the voice ends inside the loop", r), (double) hardEnd,
                                        (double) forward.start, (double) forward.start, (double) forward.end - 1.0, "frame"));

        const auto rms = [] (const std::vector<float>& y)
        {
            double e = 0.0;
            for (const auto v : y)
                e += (double) v * v;
            return std::sqrt (e / (double) std::max<size_t> (1, y.size()));
        };
        if (rms (reference) < 0.3)
            rows.push_back (kit::gated (gate, group, kit::format ("r %.2f: the reference render sounds", r), rms (reference), 0.354, 0.3, 1.0, ""));
        return rows;
    }

    //==========================================================================
    struct RealLoop
    {
        const char* file;
        int root;
        std::int64_t s, e, x;
        float corr;
        double step, jump, stepX0, jumpX0;      // the analysis prototype's figures (with the crossfade, and X = 0)
    };

    // The rank-0 loops of the analysis prototype (aloop.py, corr rule), recomputed for this gate.
    constexpr RealLoop realLoops[] {
        { "vsco-PSBassoon_A#1_v2_1", 46, 89568, 102052, 1526, 0.9998f, 0.223, 0.807, 0.319, 0.899 },
        { "vsco-LLVln_ArcoVib_G4_f", 67, 58518, 92374, 701, 0.8461f, 0.413, 0.806, 0.369, 0.842 },
        { "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", 60, 120403, 124955, 835, 0.9943f, 0.081, 0.906, 0.083, 0.914 },
        { "vsco-ViolaEns_susvib_B2_v2_1", 59, 47143, 95632, 2974, 0.8707f, 0.440, 0.952, 1.674, 1.046 },
    };

    enum class LoopCase
    {
        hard,
        own,
        modulated
    };

    const char* caseName (LoopCase c)
    {
        switch (c)
        {
            case LoopCase::hard: return "X = 0";
            case LoopCase::own: return "own crossfade";
            case LoopCase::modulated: return "own crossfade, modulated";
        }
        return "?";
    }

    /** A pass the voice took: it left the file at `end`, went on at `land`, crossfaded over the `x` frames before. */
    struct Pass
    {
        std::int64_t end = 0, land = 0;
        double x = 0.0;                     // from where the voice met the crossfade, between two frames
    };

    /** The engine's own player, its passes logged. */
    class LoggingPlayer final : public player::SamplePlayer
    {
    public:
        LoggingPlayer (std::unique_ptr<player::SamplePlayer> p, std::shared_ptr<std::vector<Pass>> l)
            : inner (std::move (p)), zone (dynamic_cast<player::ZonePlayer&> (*inner)), log (std::move (l))
        {
        }

        void start (const player::StartParams& p) noexcept override
        {
            asked = p.region.loop.crossfade;
            decided = false;
            inner->start (p);
        }
        void beginTick (double r) noexcept override { inner->beginTick (r); }
        void setLoop (const player::LoopSpec& l) noexcept override
        {
            asked = l.crossfade;
            inner->setLoop (l);
        }
        void release() noexcept override { inner->release(); }
        bool finished() const noexcept override { return inner->finished(); }
        int channels() const noexcept override { return inner->channels(); }
        player::Pos position() const noexcept override { return inner->position(); }
        std::int64_t framesAhead() const noexcept override { return inner->framesAhead(); }
        bool starved() const noexcept override { return inner->starved(); }

        /** The gate renders blocks of one sample, so a render passes at most one seam. */
        void render (float* const* out, int n) noexcept override
        {
            const auto loop = zone.loopInForce();
            const auto before = position();
            const auto whole = (double) player::wholePos (1);
            inner->render (out, n);
            const auto after = position();
            if (loop.mode == player::LoopMode::forward && after < before)
            {
                const auto back = std::llround (((double) (before - after) + (double) zone.increment()) / whole);
                log->push_back ({ loop.end, loop.end - back, x });
                decided = false;
            }

            // The player settles a seam as a render ends, on the loop asked for by then.
            const auto now = zone.loopInForce();
            const auto left = (double) (player::wholePos (now.end) - after) / whole;
            if (now.mode == player::LoopMode::forward && ! decided && left <= (double) now.crossfade)
            {
                x = std::min (left, (double) std::min (now.crossfade, asked));
                decided = true;
            }
        }

    private:
        std::unique_ptr<player::SamplePlayer> inner;
        player::ZonePlayer& zone;
        std::shared_ptr<std::vector<Pass>> log;
        std::int64_t asked = 0;
        double x = 0.0;
        bool decided = false;
    };

    class LoggingFactory final : public player::PlayerFactory
    {
    public:
        explicit LoggingFactory (std::shared_ptr<std::vector<Pass>> l) : log (std::move (l)) {}
        void prepare (double hostRate) override { inner->prepare (hostRate); }
        std::unique_ptr<player::SamplePlayer> create() override { return std::make_unique<LoggingPlayer> (inner->create(), log); }
        double switchRatio() const noexcept override { return inner->switchRatio(); }

    private:
        std::unique_ptr<player::PlayerFactory> inner = player::makePlayerFactory();
        std::shared_ptr<std::vector<Pass>> log;
    };

    /** The passes end to end, each crossfaded into the next as the player does; `seams` receives where each ends in it. */
    juce::AudioBuffer<float> bake (const juce::AudioBuffer<float>& file, const std::vector<Pass>& passes, float corr, std::vector<std::int64_t>& seams)
    {
        const auto frames = (std::int64_t) file.getNumSamples();
        seams.clear();
        std::int64_t from = 0, length = 0;
        for (const auto& p : passes)
        {
            length += p.end - from;
            seams.push_back (length);
            from = p.land;
        }

        juce::AudioBuffer<float> out (file.getNumChannels(), (int) (length + frames - from));
        const auto gain = [corr] (double a) { return a / std::sqrt (1.0 - 2.0 * (1.0 - (double) corr) * a * (1.0 - a)); };
        for (int ch = 0; ch < file.getNumChannels(); ++ch)
        {
            std::int64_t at = 0;
            from = 0;
            for (const auto& p : passes)
            {
                out.copyFrom (ch, (int) at, file, ch, (int) from, (int) (p.end - from));
                at += p.end - from;
                for (auto i = (std::int64_t) p.x; i > 0; --i)
                {
                    const auto alpha = 1.0 - (double) i / p.x;
                    out.setSample (ch, (int) (at - i), (float) (gain (1.0 - alpha) * file.getSample (ch, (int) (p.end - i))
                                                                 + gain (alpha) * file.getSample (ch, (int) (p.land - i))));
                }
                from = p.land;
            }
            out.copyFrom (ch, (int) at, file, ch, (int) from, (int) (frames - from));
        }
        return out;
    }

    struct SeamResult
    {
        std::vector<double> mono;           // the render
        std::vector<std::int64_t> at;       // its seams, output samples
        SeamMetrics worst;
        int seams = 0;
        bool jumpValid = true;
    };

    /**
        baked: `path` holds the file up to the loop's end followed by copies of the loop, played without a
        loop, its seams where the position crosses e + k·L: the loop's own mismatch, band-limited by the
        same kernel at the same ratio (what a per-voice seam buffer would play). bakedSeams: they lie at these
        frames instead (bake).
    */
    SeamResult measureLoop (EngineRig& rig, const juce::File& path, const RealLoop& l, player::Tier tier, double r, LoopCase c, std::string* error,
                            bool baked = false, const std::vector<std::int64_t>* bakedSeams = nullptr)
    {
        auto in = bareInstrument();
        in.samples.push_back (sampleOf ("s00000001", path));
        auto zone = wholeZone ("z00000001", "s00000001", l.root);
        zone.start = std::max<std::int64_t> (0, l.s - l.x - 4096);
        zone.loop.mode = baked ? engine::LoopMode::off : engine::LoopMode::forward;
        zone.loop.start = l.s;
        zone.loop.end = l.e;
        zone.loop.crossfade = c == LoopCase::hard ? 0 : l.x;
        zone.loop.crossfadeShape = engine::LoopCrossfadeShape::correlated;
        zone.loop.crossfadeR = l.corr;
        in.groups[0].zones.push_back (zone);

        if (c == LoopCase::modulated)
        {
            in.voice.lfo[0].rateHz = 5.0f;
            in.voice.lfo[1].rateHz = 0.3f;
            in.voice.lfo[1].phase = 0.25f;
            in.voice.lfo[2].rateHz = 0.2f;
            in.voice.lfo[2].phase = 0.25f;
            engine::MatrixSlot pitch;
            pitch.id = "m000000a1";
            pitch.source.source = engine::ModSource::lfo1;
            pitch.target = engine::ModTarget::pitch;
            pitch.amount = 1.0f;
            auto position = pitch;
            position.id = "m000000a2";
            position.source.source = engine::ModSource::lfo2;
            position.target = engine::ModTarget::loopPosition;
            position.amount = 0.1f;
            auto length = pitch;
            length.id = "m000000a3";
            length.source.source = engine::ModSource::lfo3;
            length.target = engine::ModTarget::loopLength;
            length.amount = 0.1f;
            in.matrix.push_back (pitch);
            in.matrix.push_back (position);
            in.matrix.push_back (length);
        }

        SeamResult out;
        if (! rig.load (in, error))
            return out;
        const auto handle = rig.instrument().groups[0].zones[0].handle;

        rig.engine().reset();
        setTier (rig, tier);
        const auto v = 12.0 * std::log2 (r);
        const auto key = l.root + (int) std::lround (v);
        rig.context.parameters.tune = (float) (v - std::round (v));

        const auto rate = rig.setup().hostRate;
        const auto frameLength = (std::int64_t) std::exp2 (std::round (std::log2 (0.023 * rate)));
        const auto slack = c == LoopCase::modulated ? 1.25 : 1.02;
        const auto total = (std::int64_t) (slack * ((double) (l.e - zone.start) + 3.2 * (double) (l.e - l.s)) / r) + 4 * frameLength;

        std::vector<std::int64_t> frames;
        frames.reserve ((size_t) total + 1);
        const auto& telemetry = rig.telemetry();
        const auto rendered = rig.render ({ events::on (0, key) }, total, { 1, 0u, false }, [&] (std::int64_t)
                                          {
                                              std::int64_t frame = -1;
                                              for (const auto& voice : telemetry.voices)
                                                  if (const auto packed = voice.zoneAndFrame.load(); engine::VoiceTelemetry::zoneOf (packed) == handle)
                                                      frame = engine::VoiceTelemetry::frameOf (packed);
                                              frames.push_back (frame);
                                          });

        // frames[n] is the position after sample n − 1: a step back at n puts the seam's first sample at n − 1.
        std::vector<std::int64_t> seams;
        for (size_t n = 2; n < frames.size(); ++n)
        {
            if (frames[n] < 0 || frames[n - 1] < 0)
                continue;
            if (baked)
            {
                const auto boundary = [&] (std::int64_t f) -> std::int64_t
                {
                    if (bakedSeams != nullptr)
                        return std::upper_bound (bakedSeams->begin(), bakedSeams->end(), f) - bakedSeams->begin();
                    return f < l.e ? -1 : (f - l.e) / (l.e - l.s);
                };
                if (boundary (frames[n]) > boundary (frames[n - 1]))
                    seams.push_back ((std::int64_t) n - 1);
            }
            else if (frames[n] < frames[n - 1])
            {
                seams.push_back ((std::int64_t) n - 1);
            }
        }

        std::vector<double> m ((size_t) total);
        for (std::int64_t i = 0; i < total; ++i)
            m[(size_t) i] = 0.5 * ((double) rendered.main (0)[(size_t) i] + (double) rendered.main (1)[(size_t) i]);

        out.seams = (int) seams.size();
        out.worst.step = -1.0;
        out.worst.jump = -1.0;
        for (size_t k = 0; k + 1 < seams.size() && k < 2; ++k)
        {
            const auto s = seamMetrics (m, seams[k], seams[k + 1], rate);
            if (std::isnan (s.step))
                continue;
            out.worst.step = std::max (out.worst.step, s.step);
            out.worst.jump = std::max (out.worst.jump, s.jump);
            out.jumpValid = out.jumpValid && s.jumpValid;
        }
        if (out.worst.step < 0.0)
            out.worst = {};
        out.mono = std::move (m);
        out.at = std::move (seams);
        return out;
    }

    std::vector<Row> realLoopRows (const RealLoop& l, player::Tier tier, const std::vector<double>& ratios, const std::string& corpus,
                                   Options::SeamSet set)
    {
        const auto path = juce::File (corpus).getChildFile (juce::String (l.file) + ".flac");
        const auto group = kit::format ("%s, %s", l.file, tierName (tier));
        if (! path.existsAsFile())
            return { kit::gated (gate, group, "the excerpt", 1.0, 0.0, 0.0, 0.0, "", "missing: " + path.getFullPathName().toStdString()) };

        RigSetup setup;
        setup.hostRate = 44100.0;
        setup.maxBlock = 16;
        const auto passesTaken = std::make_shared<std::vector<Pass>>();
        setup.playerFactory = [passesTaken] { return std::make_unique<LoggingFactory> (passesTaken); };
        EngineRig rig (setup);
        setup.playerFactory = nullptr;

        double fileRate = 0.0;
        const auto decoded = testing::decodeFile (path, &fileRate);
        if (! decoded)
            return { kit::gated (gate, group, "decode", 1.0, 0.0, 0.0, 0.0, "") };
        const auto length = l.e - l.s, passes = (std::int64_t) 8;
        juce::AudioBuffer<float> bakedAudio (decoded->getNumChannels(), (int) (l.e + passes * length));
        for (int ch = 0; ch < decoded->getNumChannels(); ++ch)
        {
            bakedAudio.copyFrom (ch, 0, *decoded, ch, 0, (int) l.e);
            for (std::int64_t k = 0; k < passes; ++k)
                bakedAudio.copyFrom (ch, (int) (l.e + k * length), *decoded, ch, (int) l.s, (int) length);
        }
        // The same passes with the crossfade baked in (a pre-loop crossfade): what the own-crossfade rows play.
        auto fadedAudio = bakedAudio;
        for (int ch = 0; ch < decoded->getNumChannels(); ++ch)
            for (std::int64_t k = -1; k < passes; ++k)
                for (std::int64_t i = 0; i < l.x; ++i)
                {
                    const auto alpha = ((double) i + 0.5) / (double) l.x;
                    const auto gain = [&] (double a) { return a / std::sqrt (1.0 - 2.0 * (1.0 - (double) l.corr) * a * (1.0 - a)); };
                    const auto at = l.e + k * length - l.x + i;
                    fadedAudio.setSample (ch, (int) at, (float) (gain (1.0 - alpha) * decoded->getSample (ch, (int) (l.e - l.x + i))
                                                                 + gain (alpha) * decoded->getSample (ch, (int) (l.s - l.x + i))));
                }
        MemoryFiles memory;
        const auto bakedPath = memory.add ("baked", bakedAudio, fileRate);
        const auto fadedPath = memory.add ("faded", fadedAudio, fileRate);
        auto bakedSetup = setup;
        bakedSetup.readers = memory.source();
        EngineRig bakedRig (bakedSetup);

        std::vector<Row> rows;
        std::string error;
        int movedFiles = 0;
        const auto wantsUnmodulated = set != Options::SeamSet::modulated;
        const auto unity = wantsUnmodulated ? measureLoop (rig, path, l, tier, 1.0, LoopCase::hard, &error) : SeamResult {};
        if (! error.empty())
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "", error) };
        const auto inf = std::numeric_limits<double>::infinity();

        for (const auto r : ratios)
            for (const auto c : { LoopCase::hard, LoopCase::own, LoopCase::modulated })
            {
                if ((c == LoopCase::modulated) != (set == Options::SeamSet::modulated) && set != Options::SeamSet::all)
                    continue;

                passesTaken->clear();
                const auto res = juce::exactlyEqual (r, 1.0) && c == LoopCase::hard ? unity : measureLoop (rig, path, l, tier, r, c, &error);
                const auto item = kit::format ("r %.2f, %s", r, caseName (c));
                if (res.seams < 3 || std::isnan (res.worst.step))
                {
                    rows.push_back (kit::gated (gate, group, item + ": seams found", (double) res.seams, 3.0, 3.0, inf, "",
                                                "fewer than three wraps in the render"));
                    continue;
                }

                const auto analysis = c == LoopCase::hard ? kit::format ("analysis at r 1: step %.3f, jump %.3f", l.stepX0, l.jumpX0)
                                                          : kit::format ("analysis at r 1: step %.3f, jump %.3f", l.step, l.jump);
                if (c == LoopCase::hard)
                {
                    // The bound: 1.5 x the loop's own mismatch played at the same ratio (the baked passes), not at r = 1 (*Gate 5* in the player NOTES).
                    const auto own = measureLoop (bakedRig, bakedPath, l, tier, r, LoopCase::hard, &error, true);
                    const auto bound = 1.5 * own.worst.step;
                    rows.push_back (kit::gated (gate, group, item + ": step", res.worst.step, own.worst.step, -inf, bound, "",
                                                kit::format ("bound 1.5 x %.3f (the baked passes at this r); at r 1 %.3f; ", own.worst.step, unity.worst.step)
                                                    + analysis));
                    rows.push_back (kit::reported (gate, group, item + ": jump", res.worst.jump, "",
                                                   kit::format ("baked %.3f", own.worst.jump) + (res.jumpValid ? "" : "; fewer than 4 body frames")));
                    continue;
                }

                if (c == LoopCase::own)
                {
                    // No rougher than the body, or than the same loop with its crossfade baked into the file at this ratio
                    // (the loop's own seam, which the player cannot improve: player NOTES, Gate 5).
                    const auto faded = measureLoop (bakedRig, fadedPath, l, tier, r, LoopCase::hard, &error, true);
                    const auto stepBound = std::max (1.0, 1.01 * faded.worst.step), jumpBound = std::max (1.0, 1.01 * faded.worst.jump);
                    rows.push_back (kit::gated (gate, group, item + ": step", res.worst.step, 1.0, -inf, stepBound, "",
                                                kit::format ("faded passes %.4f; ", faded.worst.step) + analysis));
                    if (res.jumpValid)
                        rows.push_back (kit::gated (gate, group, item + ": jump", res.worst.jump, 1.0, -inf, jumpBound, "",
                                                    kit::format ("faded passes %.4f", faded.worst.jump)));
                    else
                        rows.push_back (kit::reported (gate, group, item + ": jump", res.worst.jump, "",
                                                       "fewer than 4 body frames between seams: the prototype divides by the seam itself"));
                    continue;
                }

                // The same bound: the very passes the modulation led to, each with its landing and crossfade (Settled 107).
                std::vector<std::int64_t> bakedSeams;
                const auto taken = *passesTaken;
                const auto movedPath = memory.add (kit::format ("moved %d", movedFiles++), bake (*decoded, taken, l.corr, bakedSeams), fileRate);
                const auto moved = measureLoop (bakedRig, movedPath, l, tier, r, LoopCase::modulated, &error, true, &bakedSeams);
                if (moved.at.size() < 3 || std::abs (moved.at[2] - res.at[2]) > 1)
                {
                    rows.push_back (kit::gated (gate, group, item + ": the baked passes meet the player's seams", (double) moved.at.size(), 3.0, 3.0, inf, "",
                                                error));
                    continue;
                }
                double peak = 0.0, apart = 0.0;
                for (size_t n = 0; n < std::min ({ (size_t) res.at[2], res.mono.size(), moved.mono.size() }); ++n)
                {
                    peak = std::max (peak, std::abs (res.mono[n]));
                    apart = std::max (apart, std::abs (res.mono[n] - moved.mono[n]));
                }
                rows.push_back (kit::reported (gate, group, item + ": from the baked passes", kit::toDb (apart / peak), "dB"));
                rows.push_back (kit::gated (gate, group, item + ": step", res.worst.step, 1.0, -inf, std::max (1.0, 1.01 * moved.worst.step), "",
                                            kit::format ("baked passes %.4f; ", moved.worst.step) + analysis));
                if (res.jumpValid)
                    rows.push_back (kit::gated (gate, group, item + ": jump", res.worst.jump, 1.0, -inf, std::max (1.0, 1.01 * moved.worst.jump), "",
                                                kit::format ("baked passes %.4f", moved.worst.jump)));
                else
                    rows.push_back (kit::reported (gate, group, item + ": jump", res.worst.jump, "",
                                                   "fewer than 4 body frames between seams: the prototype divides by the seam itself"));
            }
        return rows;
    }
} // namespace

std::vector<Row> seams (const Options& o)
{
    std::vector<kit::Job> jobs;

    const auto periodicTiers = o.quick ? std::vector<player::Tier> { player::Tier::standard }
                                       : std::vector<player::Tier> { player::Tier::standard, player::Tier::high, player::Tier::render };
    const auto periodicRatios = o.quick ? std::vector<double> { 0.97, 1.0, 2.71, 7.9 } : std::vector<double> { 0.5, 0.97, 1.0, 1.5, 2.71, 4.3, 7.9 };
    if (o.seamSet != Options::SeamSet::modulated)
        for (const auto tier : periodicTiers)
            for (const auto r : periodicRatios)
                jobs.push_back ([=] { return periodicRows (tier, r); });

    const auto corpus = kit::corpusDir (o);
    const auto loopTiers = o.quick ? std::vector<player::Tier> { player::Tier::standard } : std::vector<player::Tier> { player::Tier::standard, player::Tier::high };
    const auto ratios = o.quick ? std::vector<double> { 0.97, 1.0, 2.71 } : std::vector<double> { 0.5, 0.97, 1.0, 1.5, 2.71, 4.3 };
    for (const auto& l : realLoops)
    {
        if (o.quick && l.e - l.s > 20000)
            continue;
        for (const auto tier : loopTiers)
            jobs.push_back ([=, &l] { return realLoopRows (l, tier, ratios, corpus, o.seamSet); });
    }
    return kit::runJobs (jobs, o.jobs);
}

} // namespace agate::measure
