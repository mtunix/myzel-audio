// Gate 7 through the processor (src/dsp/engine/NOTES.md, Gates: the event script): a seeded MIDI
// script of 20 s, 400 notes over keys 24…108, controller sweeps, bend, aftertouch, sustain and
// sostenuto, a key switch every 2 s; an instrument of twelve groups on all nine buses (two
// round-robin chains, cycle and random, a choke pair, release triggers, a CC crossfade between two
// layers, key-switched groups, loops, a one-shot, a reversed zone, files at 44.1, 48 and 96 kHz), an
// SVF and the ladder, drive, three envelopes, four LFOs (two synced to a steady 120 BPM transport).
// Every source and every M1 target appears in the matrix: the 41 targets need two matrices of 24
// slots, so the script runs on two instrument variants. Four passes: Poly, MPE, Mono with glide,
// Legato with glide (the Poly Mode parameter is static within a render: a change lands on a block
// boundary, which differs between block plans). Tiers: Draft, Standard and High resident in real
// time, Render offline streaming (H = 4 096, the voices wait for their data). Each render at blocks
// 1, 7, 64 and seeded random sizes is compared with the render at block 512 on all 18 channels, to
// the bit.
//
// Goldens (tests/golden/<tier>.f32): 0.75 s of Main from 2.0 s, the Poly pass of variant A at block
// 512, interleaved float32. Compared at an error ≤ −100 dB of the golden's energy: the tiers' own
// windows differ by −62 dB (Standard, High) and −89 dB (High, Render), so Basalt's −60 dB could not
// tell one tier from another; the margin left is for other compilers' rounding. Re-recorded with
// --update-golden or AGATE_UPDATE_GOLDEN=1, only for an intended sound change.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"
#include "support/ProcessorRig.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "determinism";
    constexpr double hostRate = 48000.0;
    constexpr int maxBlock = 512, numOut = 2 * engine::numOutputBuses;
    constexpr double goldenFrom = 2.0, goldenSeconds = 0.75;

    const char* tierName (player::Tier t)
    {
        static const char* names[] { "Draft", "Standard", "High", "Render" };
        return names[(int) t];
    }

    /** A steady 120 BPM transport, playing, its position following the samples rendered. */
    class SteadyPlayHead final : public juce::AudioPlayHead
    {
    public:
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (120.0);
            info.setIsPlaying (true);
            info.setTimeInSamples (samples);
            info.setTimeInSeconds ((double) samples / hostRate);
            info.setPpqPosition ((double) samples / hostRate * 2.0);
            info.setTimeSignature (TimeSignature { 4, 4 });
            return info;
        }

        juce::int64 samples = 0;
    };

    //==========================================================================
    struct SampleSet
    {
        testing::TempFolder folder;
        std::vector<juce::File> files;
    };

    /** Four harmonic tones with a little noise: 44.1 kHz stereo with a fade-in, 48 kHz mono, 96 kHz stereo, 44.1 kHz mono. */
    std::unique_ptr<SampleSet> writeSamples()
    {
        auto set = std::make_unique<SampleSet>();
        struct Spec
        {
            double rate, seconds, f0;
            int channels, bits;
        };
        const Spec specs[] { { 44100.0, 3.0, 220.0, 2, 24 }, { 48000.0, 2.5, 261.63, 1, 16 }, { 96000.0, 1.5, 196.0, 2, 32 }, { 44100.0, 2.0, 329.63, 1, 16 } };
        juce::Random noise (7);
        for (size_t i = 0; i < std::size (specs); ++i)
        {
            const auto& s = specs[i];
            const auto n = (int) (s.seconds * s.rate);
            juce::AudioBuffer<float> b (s.channels, n);
            for (int ch = 0; ch < s.channels; ++ch)
                for (int k = 0; k < n; ++k)
                {
                    double v = 0.0;
                    for (int h = 1; h <= 8; ++h)
                        v += std::sin (2.0 * std::numbers::pi * s.f0 * h * (1.0 + 0.002 * ch) * k / s.rate) / h;
                    const auto fade = i == 0 ? std::min (1.0, k / (0.05 * s.rate)) : 1.0;
                    b.setSample (ch, k, (float) (fade * (0.25 * v + 0.02 * (noise.nextFloat() - 0.5f))));
                }
            const auto file = set->folder.dir.getChildFile (kit::format ("gate7-%zu.wav", i));
            testing::writeWav (file, b, s.rate, s.bits);
            set->files.push_back (file);
        }
        return set;
    }

    engine::Zone zone (const char* id, const char* sample, int root, int lo, int hi)
    {
        auto z = wholeZone (id, sample, root);
        z.keyLo = lo;
        z.keyHi = hi;
        return z;
    }

    engine::Group group (const char* id, int output)
    {
        engine::Group g;
        g.id = id;
        g.name = id;
        g.output = output;
        return g;
    }

    /** The amount of a slot: moderate in each target's unit. */
    float amountFor (engine::ModTarget t)
    {
        using U = engine::TargetUnit;
        switch (engine::infoOf (t).unit)
        {
            case U::semitones: return t == engine::ModTarget::pitch ? 0.4f : 12.0f;
            case U::velocitySteps: return 20.0f;
            case U::reachFraction: return 0.05f;
            case U::loopLengths: return 0.05f;
            case U::octaves: return 0.3f;
            case U::unit: return 0.2f;
            case U::gainFactor: return -0.3f;
            case U::decibels: return -3.0f;
            case U::pan: return 0.3f;
            case U::none: break;
        }
        return 0.0f;
    }

    /** Variant 0 maps targets 1…24, variant 1 targets 25…41 (and seven of the first again); sources cycle through all 21. */
    engine::Instrument scriptInstrument (const SampleSet& set, int variant)
    {
        auto in = bareInstrument();
        for (size_t i = 0; i < set.files.size(); ++i)
            in.samples.push_back (sampleOf (kit::format ("s%08zx", i + 1), set.files[i]));

        auto& v = in.voice;
        v.polyphony = 48;
        v.filters[0].mode = engine::FilterMode::lowpass;
        v.filters[0].slope24 = true;
        v.filters[0].keyTrack = 0.5f;
        v.filters[1].mode = engine::FilterMode::ladder;
        v.routing = engine::FilterRouting::serial;
        v.drive = 0.15f;
        v.env[1] = { 0.0f, 0.02f, 0.01f, 0.3f, 0.4f, 0.2f, 0.3f, 1.0f, 1.0f, 0.5f };
        v.env[2] = { 0.05f, 0.1f, 0.0f, 0.6f, 0.2f, 0.4f, -0.5f, 0.5f, 1.0f, 0.0f };
        v.lfo[0].rateHz = 5.0f;
        v.lfo[1].shape = engine::LfoShape::triangle;
        v.lfo[1].sync = true;
        v.lfo[1].syncRate = { engine::SyncDivision::eighth, engine::SyncFeel::straight };
        v.lfo[2].shape = engine::LfoShape::sampleHold;
        v.lfo[2].sync = true;
        v.lfo[2].syncRate = { engine::SyncDivision::quarter, engine::SyncFeel::dotted };
        v.lfo[3].shape = engine::LfoShape::smoothRandom;
        v.lfo[3].poly = false;
        v.lfo[3].rateHz = 1.3f;
        v.lfo[0].delay = 0.05f;
        v.lfo[0].fade = 0.1f;
        v.keySwitch = engine::KeySwitchRange { 12, 13, 12, {} };

        // Layers: two velocity layers with a crossfade, looped.
        auto& layers = in.groups[0];
        layers.output = 0;
        auto soft = zone ("z00000101", "s00000001", 57, 24, 108);
        soft.velHi = 70;
        soft.velFadeOut = 20;
        soft.loop = { engine::LoopMode::forward, 44100, 110000, 4000, engine::LoopCrossfadeShape::equalPower, 1.0f, false };
        auto loud = zone ("z00000102", "s00000003", 55, 24, 108);
        loud.velLo = 50;
        loud.velFadeIn = 20;
        loud.loop = { engine::LoopMode::alternate, 30000, 120000, 0, engine::LoopCrossfadeShape::equalGain, 1.0f, false };
        layers.zones = { soft, loud };

        auto xfade = group ("g00000002", 1);
        xfade.crossfadeSource = engine::CrossfadeSource::cc;
        xfade.crossfadeNumber = 1;
        auto a = zone ("z00000201", "s00000002", 60, 24, 108);
        a.velFadeOut = 126;
        a.loop = { engine::LoopMode::forward, 20000, 90000, 2000, engine::LoopCrossfadeShape::correlated, 0.8f, true };
        auto b = zone ("z00000202", "s00000004", 64, 24, 108);
        b.velFadeIn = 126;
        xfade.zones = { a, b };
        in.groups.push_back (xfade);

        for (int i = 0; i < 2; ++i)
        {
            auto g = group (i == 0 ? "g00000003" : "g00000004", 2);
            g.rules.roundRobin = engine::RoundRobinRule { "cycle", i + 1, 2, engine::RoundRobinMode::cycle };
            g.zones = { zone (i == 0 ? "z00000301" : "z00000401", i == 0 ? "s00000002" : "s00000004", 60, 24, 60) };
            in.groups.push_back (g);
        }
        for (int i = 0; i < 2; ++i)
        {
            auto g = group (i == 0 ? "g00000005" : "g00000006", 3);
            g.rules.roundRobin = engine::RoundRobinRule { "random", i + 1, 2, engine::RoundRobinMode::random };
            auto z = zone (i == 0 ? "z00000501" : "z00000601", i == 0 ? "s00000003" : "s00000001", 72, 61, 108);
            z.reverse = i == 1;
            g.zones = { z };
            in.groups.push_back (g);
        }

        auto chokes = group ("g00000007", 4);
        chokes.choke.chokeClass = 1;
        chokes.zones = { zone ("z00000701", "s00000004", 40, 36, 48) };
        in.groups.push_back (chokes);
        auto choked = group ("g00000008", 4);
        choked.choke.chokedBy = 1u;
        choked.choke.fade = 0.02f;
        auto open = zone ("z00000801", "s00000002", 52, 49, 60);
        open.oneShot = true;
        choked.zones = { open };
        in.groups.push_back (choked);

        auto release = group ("g00000009", 5);
        release.rules.trigger = engine::Trigger::release;
        release.rules.releaseDecay = 12.0f;
        release.levelDb = -6.0f;
        auto tail = zone ("z00000901", "s00000004", 60, 24, 108);
        tail.end = 20000;
        release.zones = { tail };
        in.groups.push_back (release);

        for (int i = 0; i < 2; ++i)
        {
            auto g = group (i == 0 ? "g0000000a" : "g0000000b", 6 + i);
            g.rules.keySwitch = engine::KeySwitchRule { 12 + i, 12 + i, engine::KeySwitchMode::last };
            auto z = zone (i == 0 ? "z00000a01" : "z00000b01", i == 0 ? "s00000003" : "s00000002", 60, 24, 108);
            z.start = 2000;
            z.fadeIn = 300;
            g.zones = { z };
            in.groups.push_back (g);
        }

        auto bent = group ("g0000000c", 8);
        bent.rules.bend = engine::FloatRange { -1.0f, 0.2f };
        bent.pan = -0.4f;
        bent.zones = { zone ("z00000c01", "s00000001", 48, 24, 84) };
        in.groups.push_back (bent);

        // The matrix: 24 slots, every source used, the variant's targets.
        in.matrix.clear();
        std::vector<engine::ModTarget> targets;
        for (int t = 1; t <= engine::numM1Targets; ++t)
            targets.push_back ((engine::ModTarget) t);
        const auto first = variant == 0 ? 0 : 24;
        for (int i = 0; i < 24; ++i)
        {
            const auto t = targets[(size_t) ((first + i) % (int) targets.size())];
            const auto source = (engine::ModSource) (1 + (i + 7 * variant) % (engine::numModSources - 1));
            engine::MatrixSlot slot;
            slot.id = kit::format ("m%08x", 0x100 * (variant + 1) + i);
            slot.source.source = source;
            slot.source.number = source == engine::ModSource::cc ? 74 : source == engine::ModSource::macro ? 1 : 0;
            slot.target = t;
            slot.amount = amountFor (t);
            if (i % 5 == 0)
            {
                slot.via.source = engine::ModSource::modWheel;
                slot.amountAtViaMin = 0.5f * slot.amount;
            }
            in.matrix.push_back (slot);
        }
        return in;
    }

    //==========================================================================
    enum class Pass
    {
        poly,
        mpe,
        mono,
        legato
    };

    const char* passName (Pass p)
    {
        static const char* names[] { "Poly", "MPE", "Mono, glide 80 ms", "Legato, glide 80 ms" };
        return names[(int) p];
    }

    // The standard leaves std::uniform_*_distribution's algorithms to the library (libc++ draws other
    // scripts from the same seed), so the script spells out libstdc++'s, which the goldens were recorded with.

    /** libstdc++'s uniform_real_distribution<double> on mt19937: generate_canonical from two draws. */
    double uniformReal (std::mt19937& rng, double lo, double hi)
    {
        auto sum = (double) rng();
        sum += (double) rng() * 4294967296.0;
        auto u = sum / 18446744073709551616.0;
        if (u >= 1.0)
            u = std::nextafter (1.0, 0.0);
        // Two statements, so no compiler fuses them into an FMA.
        const auto scaled = u * (hi - lo);
        return scaled + lo;
    }

    /** libstdc++'s uniform_int_distribution<int> on mt19937: Lemire's nearly divisionless method. */
    int uniformInt (std::mt19937& rng, int lo, int hi)
    {
        const auto range = (std::uint32_t) (hi - lo) + 1u;
        auto product = (std::uint64_t) (std::uint32_t) rng() * range;
        if ((std::uint32_t) product < range)
        {
            const auto threshold = (0u - range) % range;
            while ((std::uint32_t) product < threshold)
                product = (std::uint64_t) (std::uint32_t) rng() * range;
        }
        return lo + (int) (product >> 32);
    }

    /** The seeded script as timed MIDI: (sample, message). */
    std::vector<std::pair<std::int64_t, juce::MidiMessage>> script (double seconds, int notes, Pass pass)
    {
        std::vector<std::pair<std::int64_t, juce::MidiMessage>> out;
        std::mt19937 rng (0x41474154u);
        const auto total = (std::int64_t) (seconds * hostRate);
        const auto at = [&] (double s) { return std::min (total - 1, (std::int64_t) (s * hostRate)); };
        const auto when = [&] { return uniformReal (rng, 0.05, seconds - 0.1); };
        const auto length = [&] { return uniformReal (rng, 0.03, 1.5); };
        const auto unit = [&] { return uniformReal (rng, 0.0, 1.0); };
        const auto keys = [&] { return uniformInt (rng, 24, 108); };
        const auto velocities = [&] { return uniformInt (rng, 1, 127); };

        if (pass == Pass::mpe)
            for (const auto& m : juce::MPEMessages::setLowerZone (7, 48, 2))
                out.emplace_back (0, m.getMessage());

        for (int i = 0; i < notes; ++i)
        {
            const auto t = when(), len = length();
            const auto key = keys(), vel = velocities();
            const auto channel = pass == Pass::mpe ? 2 + i % 7 : 1;
            out.emplace_back (at (t), juce::MidiMessage::noteOn (channel, key, (juce::uint8) vel));
            out.emplace_back (at (t + len), juce::MidiMessage::noteOff (channel, key, (juce::uint8) velocities()));
            if (i % 9 == 0)
                out.emplace_back (at (t + 0.3 * len), juce::MidiMessage::aftertouchChange (channel, key, (int) (127 * unit())));
            if (pass == Pass::mpe)
            {
                for (int k = 1; k <= 4; ++k)
                {
                    const auto s = t + len * k / 5.0;
                    out.emplace_back (at (s), juce::MidiMessage::pitchWheel (channel, 8192 + (int) (3000 * std::sin (k + i))));
                    out.emplace_back (at (s), juce::MidiMessage::channelPressureChange (channel, (int) (64 + 50 * std::sin (2 * k + i))));
                    out.emplace_back (at (s), juce::MidiMessage::controllerEvent (channel, 74, (int) (64 + 60 * std::cos (k + i))));
                }
            }
        }

        // Controller sweeps every 10 ms; bend and channel aftertouch every 20 ms.
        for (double s = 0.0; s < seconds; s += 0.01)
        {
            out.emplace_back (at (s), juce::MidiMessage::controllerEvent (1, 1, (int) (63.5 + 63.5 * std::sin (0.7 * s))));
            out.emplace_back (at (s), juce::MidiMessage::controllerEvent (1, 74, (int) (63.5 + 63.5 * std::sin (1.3 * s + 1.0))));
            out.emplace_back (at (s), juce::MidiMessage::controllerEvent (1, 11, (int) (100 + 27 * std::sin (0.4 * s))));
            out.emplace_back (at (s), juce::MidiMessage::controllerEvent (1, 7, (int) (110 + 17 * std::sin (0.25 * s))));
            if (std::fmod (s, 0.02) < 0.01)
            {
                out.emplace_back (at (s), juce::MidiMessage::pitchWheel (1, 8192 + (int) (4000 * std::sin (0.9 * s))));
                out.emplace_back (at (s), juce::MidiMessage::channelPressureChange (1, (int) (63.5 + 63.5 * std::sin (2.1 * s))));
            }
        }
        for (double s = 1.0; s < seconds; s += 3.1)
        {
            out.emplace_back (at (s), juce::MidiMessage::controllerEvent (1, 64, 127));
            out.emplace_back (at (s + 0.8), juce::MidiMessage::controllerEvent (1, 64, 0));
            out.emplace_back (at (s + 1.2), juce::MidiMessage::controllerEvent (1, 66, 127));
            out.emplace_back (at (s + 1.9), juce::MidiMessage::controllerEvent (1, 66, 0));
        }
        for (double s = 2.0; s < seconds; s += 2.0)
        {
            const auto key = ((int) (s / 2.0)) % 2 == 0 ? 13 : 12;
            out.emplace_back (at (s), juce::MidiMessage::noteOn (1, key, (juce::uint8) 100));
            out.emplace_back (at (s + 0.05), juce::MidiMessage::noteOff (1, key, (juce::uint8) 0));
        }

        std::stable_sort (out.begin(), out.end(), [] (const auto& x, const auto& y) { return x.first < y.first; });
        return out;
    }

    struct Render
    {
        std::array<std::vector<float>, numOut> channels;
        std::uint32_t underruns = 0;
        bool ok = false;
        std::string error;
    };

    Render renderProcessor (const SampleSet& set, int variant, Pass pass, player::Tier tier, const Blocks& blocks, double seconds, int notes)
    {
        Render out;
        AgateProcessor p;
        if (! p.setBusesLayout (testing::layout (juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo(), 0xffu)))
        {
            out.error = "bus layout";
            return out;
        }
        p.prepareToPlay (hostRate, maxBlock);
        const auto offline = tier == player::Tier::render;
        p.setNonRealtime (offline);
        testing::setParameter (p, params::quality, (float) std::min ((int) tier, 2));
        testing::setParameter (p, params::polyMode, pass == Pass::mono ? 1.0f : pass == Pass::legato ? 2.0f : 0.0f);
        testing::setParameter (p, params::glide, pass == Pass::mono || pass == Pass::legato ? 80.0f : 0.0f);
        testing::setParameter (p, params::macro1, 35.0f);

        stream::StreamSettings settings;
        settings.loadIntoRam = ! offline;
        settings.preloadFrames = 4096;
        p.getInstrumentHost().setStreamSettings (settings);

        auto instrument = scriptInstrument (set, variant);
        engine::assignHandles (instrument);
        p.setInstrumentData (instrument, {});
        if (! testing::waitUntilSettled (p))
        {
            out.error = "the instrument did not settle";
            return out;
        }

        SteadyPlayHead head;
        p.setPlayHead (&head);

        const auto events = script (seconds, notes, pass);
        const auto total = (std::int64_t) (seconds * hostRate);
        for (auto& c : out.channels)
            c.assign ((size_t) total, 0.0f);

        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> buffer (channels, maxBlock);
        std::mt19937 rng (blocks.randomSeed);
        std::uniform_int_distribution<int> sizes (1, maxBlock);
        size_t next = 0;
        for (std::int64_t pos = 0; pos < total;)
        {
            const auto n = (int) std::min<std::int64_t> (total - pos, blocks.randomSeed != 0 ? sizes (rng) : blocks.size);
            juce::MidiBuffer midi;
            while (next < events.size() && events[next].first < pos + n)
            {
                midi.addEvent (events[next].second, (int) (events[next].first - pos));
                ++next;
            }
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), channels, 0, n);
            view.clear();
            head.samples = pos;
            p.processBlock (view, midi);
            for (int bus = 0; bus < engine::numOutputBuses; ++bus)
                for (int side = 0; side < 2; ++side)
                {
                    const auto ch = p.getChannelIndexInProcessBlockBuffer (false, bus, side);
                    std::copy_n (view.getReadPointer (ch), n, out.channels[(size_t) (2 * bus + side)].begin() + pos);
                }
            pos += n;
        }
        p.setPlayHead (nullptr);
        out.underruns = p.getTelemetry().underruns.load();
        out.ok = true;
        return out;
    }

    /** The first sample index that differs on any channel, -1 if none; and how many differ. */
    std::int64_t firstDifference (const Render& a, const Render& b, long* count, int* channel)
    {
        std::int64_t first = -1;
        *count = 0;
        for (int ch = 0; ch < numOut; ++ch)
            for (size_t i = 0; i < a.channels[(size_t) ch].size(); ++i)
                if (! juce::exactlyEqual (a.channels[(size_t) ch][i], b.channels[(size_t) ch][i])
                    || std::signbit (a.channels[(size_t) ch][i]) != std::signbit (b.channels[(size_t) ch][i]))
                {
                    if (first < 0 || (std::int64_t) i < first)
                    {
                        first = (std::int64_t) i;
                        *channel = ch;
                    }
                    ++*count;
                }
        return first;
    }

    int soundingChannels (const Render& r)
    {
        int n = 0;
        for (const auto& c : r.channels)
            n += std::any_of (c.begin(), c.end(), [] (float v) { return std::abs (v) > 1.0e-6f; }) ? 1 : 0;
        return n;
    }

    double energyDb (const Render& r)
    {
        double e = 0.0;
        size_t n = 0;
        for (const auto& c : r.channels)
            for (const auto v : c)
            {
                e += (double) v * v;
                ++n;
            }
        return 10.0 * std::log10 (e / (double) std::max<size_t> (1, n) + 1.0e-30);
    }

    std::vector<float> goldenWindow (const Render& r)
    {
        std::vector<float> out;
        const auto from = (size_t) (goldenFrom * hostRate), to = from + (size_t) (goldenSeconds * hostRate);
        for (auto i = from; i < to && i < r.channels[0].size(); ++i)
        {
            out.push_back (r.channels[0][i]);
            out.push_back (r.channels[1][i]);
        }
        return out;
    }

    juce::File goldenFile (const Options& o, player::Tier tier) { return juce::File (kit::goldenDir (o)).getChildFile (juce::String (tierName (tier)) + ".f32"); }

    Row goldenRow (const Options& o, player::Tier tier, const Render& reference)
    {
        const auto window = goldenWindow (reference);
        const auto file = goldenFile (o, tier);
        const auto group = std::string ("goldens");
        const auto update = o.updateGolden || juce::SystemStats::getEnvironmentVariable ("AGATE_UPDATE_GOLDEN", {}).isNotEmpty();
        if (update)
        {
            file.getParentDirectory().createDirectory();
            file.deleteFile();
            if (auto stream = file.createOutputStream(); stream != nullptr)
                for (const auto v : window)
                    stream->writeFloat (v);
            return kit::reported (gate, group, kit::format ("%s: recorded", tierName (tier)), (double) window.size() / 2, "frames", file.getFullPathName().toStdString());
        }

        juce::MemoryBlock bytes;
        if (! file.loadFileAsData (bytes) || bytes.getSize() != window.size() * sizeof (float))
            return kit::gated (gate, group, kit::format ("%s: golden present", tierName (tier)), 0.0, 1.0, 1.0, 1.0, "",
                               "missing or the wrong length: " + file.getFullPathName().toStdString() + " (record with --update-golden)");

        juce::MemoryInputStream in (bytes, false);
        double error = 0.0, energy = 0.0;
        for (const auto v : window)
        {
            const auto g = (double) in.readFloat();
            error += ((double) v - g) * ((double) v - g);
            energy += g * g;
        }
        const auto db = error <= 0.0 ? -400.0 : 10.0 * std::log10 (error / std::max (energy, 1.0e-30));
        return kit::gated (gate, group, kit::format ("%s: error against the golden", tierName (tier)), db, -100.0, -std::numeric_limits<double>::infinity(),
                           -100.0, "dB", error <= 0.0 ? "identical" : "");
    }

    struct Plan
    {
        std::string name;
        Blocks blocks;
    };
} // namespace

std::vector<Row> determinism (const Options& o)
{
    const auto set = writeSamples();
    const auto seconds = o.quick ? 4.0 : 20.0;
    const auto notes = o.quick ? 80 : 400;

    const auto tiers = o.quick ? std::vector<player::Tier> { player::Tier::standard, player::Tier::render }
                               : std::vector<player::Tier> { player::Tier::draft, player::Tier::standard, player::Tier::high, player::Tier::render };
    const auto passes = o.quick ? std::vector<Pass> { Pass::poly, Pass::legato } : std::vector<Pass> { Pass::poly, Pass::mpe, Pass::mono, Pass::legato };
    const auto variants = o.quick ? std::vector<int> { 0 } : std::vector<int> { 0, 1 };
    std::vector<Plan> plans { { "block 1", { 1, 0u, false } }, { "block 7", { 7, 0u, false } }, { "block 64", { 64, 0u, false } }, { "random blocks", { maxBlock, 0x5eedu, false } } };
    if (o.quick)
        plans = { { "block 1", { 1, 0u, false } }, { "random blocks", { maxBlock, 0x5eedu, false } } };

    // The processor's sample store is the message thread's: one render at a time.
    std::vector<Row> rows;
    for (const auto tier : tiers)
        for (const auto variant : variants)
            for (const auto pass : passes)
            {
                const auto group = kit::format ("%s, matrix %c", tierName (tier), variant == 0 ? 'A' : 'B');
                const auto reference = renderProcessor (*set, variant, pass, tier, { maxBlock, 0u, false }, seconds, notes);
                if (! reference.ok)
                {
                    rows.push_back (kit::gated (gate, group, std::string (passName (pass)) + ": render", 1.0, 0.0, 0.0, 0.0, "", reference.error));
                    continue;
                }
                const auto level = energyDb (reference);
                rows.push_back (kit::gated (gate, group, kit::format ("%s: block 512 underruns", passName (pass)), (double) reference.underruns, 0.0, 0.0, 0.0, "",
                                            kit::format ("mean level %.1f dB over 18 channels, %d of them sound", level, soundingChannels (reference))));
                if (level < -80.0)
                    rows.push_back (kit::gated (gate, group, kit::format ("%s: the script sounds", passName (pass)), level, -40.0, -80.0,
                                                std::numeric_limits<double>::infinity(), "dB"));

                // The goldens are the full script's window; --quick runs a shorter script (GateTests checks them with goldens()).
                if (pass == Pass::poly && variant == 0 && ! o.quick)
                    rows.push_back (goldenRow (o, tier, reference));

                for (const auto& plan : plans)
                {
                    const auto r = renderProcessor (*set, variant, pass, tier, plan.blocks, seconds, notes);
                    long count = 0;
                    int channel = 0;
                    const auto first = r.ok ? firstDifference (reference, r, &count, &channel) : -2;
                    rows.push_back (kit::gated (gate, group, kit::format ("%s: %s, samples differing from block 512", passName (pass), plan.name.c_str()),
                                                r.ok ? (double) count : 1.0, 0.0, 0.0, 0.0, "",
                                                first == -1 ? "all 18 channels identical"
                                                            : first == -2 ? r.error : kit::format ("first at %.4f s on channel %d", (double) first / hostRate, channel)));
                    if (r.ok && r.underruns != 0)
                        rows.push_back (kit::gated (gate, group, kit::format ("%s: %s, underruns", passName (pass), plan.name.c_str()), (double) r.underruns, 0.0, 0.0, 0.0, ""));
                }
            }
    return rows;
}

std::vector<Row> goldens (const Options& o)
{
    const auto set = writeSamples();
    std::vector<Row> rows;
    for (const auto tier : { player::Tier::draft, player::Tier::standard, player::Tier::high, player::Tier::render })
    {
        // The goldens are the full script's (20 s, 400 notes) whatever --quick says: the window is the same either way.
        const auto reference = renderProcessor (*set, 0, Pass::poly, tier, { maxBlock, 0u, false }, 20.0, 400);
        if (! reference.ok)
        {
            rows.push_back (kit::gated (gate, "goldens", std::string (tierName (tier)) + ": render", 1.0, 0.0, 0.0, 0.0, "", reference.error));
            continue;
        }
        rows.push_back (goldenRow (o, tier, reference));
    }
    return rows;
}

} // namespace agate::measure
