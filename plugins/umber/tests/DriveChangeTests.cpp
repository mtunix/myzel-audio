/*
    How loud the chain gets while Drive, Slam or a preset changes with Auto on (issue #92). The figures and
    the reasons for the limits: PLAN.md, *Auto while Drive changes*.
*/

#include "dsp/chain/SaturatorChain.h"
#include "support/SignalAnalysis.h"
#include "ui/FactoryPresets.h"

#include "common/testing/PortableRandom.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <juce_audio_basics/juce_audio_basics.h>

using namespace umber;
using umber::dsp::ChainSettings;
using umber::dsp::SaturatorChain;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;
    constexpr int changeAt = 94 * block;              // 0.5 s: what is still settling is in the held renders too
    constexpr int length = changeAt + 47 * block;     // 0.25 s after the change
    constexpr int arrivedAt = changeAt + 1440 + 64;   // the end of Drive's 30 ms ramp, and the latency
    constexpr int window = 436;                       // 9 ms, two periods of the 220 Hz tone
    constexpr int hop = 48;

    /** Raises 100 ms of sound by about 1 dB, the smallest step one hears, when it lasts 30 ms. */
    constexpr double burstDb = 3.0;

    enum class Signal { tone, noise };

    const char* nameOf (Signal s) { return s == Signal::tone ? "tone" : "noise"; }

    /** -18 dBFS RMS in both channels; Mid and Side are loud too. */
    juce::AudioBuffer<float> input (Signal signal)
    {
        juce::AudioBuffer<float> b (2, length);
        const auto level = std::pow (10.0, -18.0 / 20.0);

        for (int ch = 0; ch < 2; ++ch)
        {
            if (signal == Signal::tone)
                b.copyFrom (ch, 0, test::sine (220.0, level * std::sqrt (2.0), rate, length, ch * 1.6).data(), length);
            else
            {
                myzel::testing::PortableRandom rng (17u + (unsigned) ch);
                for (int i = 0; i < length; ++i)
                    b.setSample (ch, i, (float) level * std::sqrt (3.0f) * rng.uniformFloat (-1.0f, 1.0f));
            }
        }
        return b;
    }

    /** a up to changeAt, then b. */
    juce::AudioBuffer<float> render (juce::AudioBuffer<float> audio, const ChainSettings& a, const ChainSettings& b)
    {
        SaturatorChain chain;
        chain.prepare (rate, block, 2);
        dsp::ChainMeters meters;

        for (int start = 0; start < length; start += block)
        {
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, start, block);
            chain.process (view, start < changeAt ? a : b, false, meters);
        }
        return audio;
    }

    double power (const juce::AudioBuffer<float>& b, int start)
    {
        double sum = 1.0e-20;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = start; i < start + window; ++i)
                sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return sum / (2 * window);
    }

    double toDb (double p) { return 10.0 * std::log10 (p); }

    struct Burst
    {
        double db = -200.0, atMs = 0.0;     // over the louder setting held on the same input
        double overLimit = -200.0;
    };

    /**
        The limit is 3 dB over the louder setting, or what the circuit itself does if that is more:
          - driven harder, it may start louder than it settles (Class A by up to 8 dB): 1 dB over that start, read with Auto off;
          - driven less, it sheds the charge of the old drive: until Drive has arrived that counts as part of the
            reference, read with the input muted; from then on, 1 dB over what the circuit does with Auto off.
        A change of circuit brings in a rested one, so nothing is allowed for the second.
    */
    Burst burst (const juce::AudioBuffer<float>& in, const ChainSettings& a, const ChainSettings& b,
                 const juce::AudioBuffer<float>& heldA, const juce::AudioBuffer<float>& heldB)
    {
        const auto drive = [] (const ChainSettings& s)
        {
            return SaturatorChain::driveDb (s.driveKnob, s.slam) + (s.stereoMode == StereoMode::midSide ? s.sideDriveDb : 0.0f);
        };
        const bool falls = drive (b) < drive (a);
        const bool sheds = falls && a.model == b.model;

        const auto moved = render (in, a, b);

        juce::AudioBuffer<float> movedOff, heldOff;
        if (sheds || ! falls)
        {
            auto offA = a, offB = b;
            offA.autoGain = offB.autoGain = false;
            movedOff = render (in, offA, offB);
            heldOff = render (in, offB, offB);
        }

        const auto circuitDb = [&] (int start) { return toDb (power (movedOff, start) / power (heldOff, start)); };

        juce::AudioBuffer<float> charge (2, length);
        charge.clear();

        if (sheds)
        {
            auto muted = in;
            muted.clear (changeAt, length - changeAt);
            charge = render (muted, a, b);
        }

        double startDb = 0.0;
        if (! falls)
            for (int start = changeAt; start + window <= length; start += hop)
                startDb = std::max (startDb, circuitDb (start));

        Burst worst;

        for (int start = changeAt; start + window <= length; start += hop)
        {
            const auto held = std::max (power (heldA, start), power (heldB, start));
            const auto now = toDb (power (moved, start));

            auto limit = toDb (held) + std::max (burstDb, startDb + 1.0);
            if (sheds && start < arrivedAt)
                limit = 2.0 * toDb (std::sqrt (held) + std::sqrt (power (charge, start))) + burstDb;   // at most in phase
            else if (sheds)
                limit = std::max (limit, toDb (power (heldB, start)) + circuitDb (start) + 1.0);

            worst.overLimit = std::max (worst.overLimit, now - limit);

            if (const auto db = now - toDb (held); db > worst.db)
            {
                worst.db = db;
                worst.atMs = 1000.0 * (start + window / 2 - changeAt) / rate;
            }
        }
        return worst;
    }

    Burst burst (const juce::AudioBuffer<float>& in, const ChainSettings& a, const ChainSettings& b)
    {
        return burst (in, a, b, render (in, a, a), render (in, b, b));
    }

    ChainSettings with (Model model, float drive, bool slam)
    {
        ChainSettings s;
        s.model = model;
        s.driveKnob = drive;
        s.slam = slam;
        return s;
    }

    ChainSettings settingsFor (const ui::FactoryPreset& p)
    {
        auto s = with (static_cast<Model> (p.model), p.drive, p.slam);
        s.tone = p.tone / params::toneRange;
        s.lowCutHz = p.lowCutHz;
        s.weight = p.weight;
        s.highCutHz = p.highCutHz;
        s.autoGain = p.autoGain;
        s.mix = p.mix / 100.0f;
        s.outputDb = p.outputDb;
        s.stereoMode = static_cast<StereoMode> (p.stereoMode);
        s.emphasis = p.emphasis / params::emphasisRange;
        s.bias = p.bias / params::biasRange;
        s.sideDriveDb = p.sideDrive;
        return s;
    }
}

TEST_CASE ("A big Drive or Slam change with Auto on does not burst", "[chain][autogain][drivechange]")
{
    for (auto signal : { Signal::tone, Signal::noise })
    {
        const auto in = input (signal);

        for (int m = 0; m < numModels; ++m)
        {
            const auto model = static_cast<Model> (m);

            auto check = [&] (const char* name, const ChainSettings& a, const ChainSettings& b)
            {
                const auto r = burst (in, a, b);
                INFO (params::modelNames()[m] << ", " << nameOf (signal) << ", " << name << ": " << r.db << " dB over at "
                                              << r.atMs << " ms, " << r.overLimit << " dB over the limit");
                CHECK (r.overLimit < 0.0);
            };

            check ("Drive 1 to 9", with (model, 1.0f, false), with (model, 9.0f, false));
            check ("Drive 9 to 1", with (model, 9.0f, false), with (model, 1.0f, false));
            check ("Slam on at 3", with (model, 3.0f, false), with (model, 3.0f, true));
            check ("Slam off at 3", with (model, 3.0f, true), with (model, 3.0f, false));
            check ("Slam on at 9", with (model, 9.0f, false), with (model, 9.0f, true));
            check ("Slam off at 9", with (model, 9.0f, true), with (model, 9.0f, false));
            check ("Drive 1 to 9 + Slam", with (model, 1.0f, false), with (model, 9.0f, true));
            check ("Drive 9 + Slam to 1", with (model, 9.0f, true), with (model, 1.0f, false));

            // M/S: Mid and Side each follow their own drive.
            auto a = with (model, 2.0f, false);
            a.stereoMode = StereoMode::midSide;
            auto b = a;
            a.sideDriveDb = -12.0f;
            b.sideDriveDb = 12.0f;
            check ("M/S, Side Drive -12 to +12", a, b);
            check ("M/S, Side Drive +12 to -12", b, a);
            b.driveKnob = 9.0f;
            check ("M/S, Drive 2 to 9 and Side Drive -12 to +12", a, b);
        }
    }
}

TEST_CASE ("Switching presets with Auto on does not burst", "[chain][autogain][drivechange][presets]")
{
    // The gentlest and the hottest factory preset of every circuit, each to each.
    std::vector<const ui::FactoryPreset*> presets;
    for (int m = 0; m < numModels; ++m)
    {
        const ui::FactoryPreset* low = nullptr;
        const ui::FactoryPreset* high = nullptr;
        for (const auto& p : ui::factoryPresets())
            if (p.model == m)
            {
                const auto db = SaturatorChain::driveDb (p.drive, p.slam);
                if (low == nullptr || db <= SaturatorChain::driveDb (low->drive, low->slam))
                    low = &p;
                if (high == nullptr || db > SaturatorChain::driveDb (high->drive, high->slam))
                    high = &p;
            }
        presets.push_back (low);
        presets.push_back (high);
    }

    for (auto signal : { Signal::tone, Signal::noise })
    {
        const auto in = input (signal);
        std::vector<juce::AudioBuffer<float>> held;
        for (const auto* p : presets)
            held.push_back (render (in, settingsFor (*p), settingsFor (*p)));

        for (size_t a = 0; a < presets.size(); ++a)
            for (size_t b = 0; b < presets.size(); ++b)
                if (a != b)
                {
                    const auto r = burst (in, settingsFor (*presets[a]), settingsFor (*presets[b]), held[a], held[b]);
                    INFO (presets[a]->name << " to " << presets[b]->name << ", " << nameOf (signal) << ": " << r.db << " dB over at "
                                           << r.atMs << " ms, " << r.overLimit << " dB over the limit");
                    CHECK (r.overLimit < 0.0);
                }
    }
}

TEST_CASE ("An ordinary Drive move with Auto on stays between the levels it passes", "[chain][autogain][drivechange]")
{
    const auto in = input (Signal::tone);

    for (int m = 0; m < numModels; ++m)
    {
        const auto model = static_cast<Model> (m);
        double lowest = 200.0, highest = -200.0;

        for (float drive = 3.0f; drive <= 5.0f; drive += 0.5f)
        {
            const auto s = with (model, drive, false);
            const auto db = toDb (power (render (in, s, s), length - window));
            lowest = std::min (lowest, db);
            highest = std::max (highest, db);
        }

        // Drive 3 to 5 in 50 ms, and back 50 ms later.
        SaturatorChain chain;
        chain.prepare (rate, block, 2);
        dsp::ChainMeters meters;
        auto moved = in;
        for (int start = 0; start < length; start += block)
        {
            const auto ms = 1000.0f * (float) (start - changeAt) / (float) rate;
            const auto drive = 3.0f + 2.0f * juce::jlimit (0.0f, 1.0f, ms / 50.0f) - 2.0f * juce::jlimit (0.0f, 1.0f, (ms - 100.0f) / 50.0f);
            juce::AudioBuffer<float> view (moved.getArrayOfWritePointers(), 2, start, block);
            chain.process (view, with (model, drive, false), false, meters);
        }

        double low = 200.0, high = -200.0;
        for (int start = changeAt; start + window <= length; start += hop)
        {
            low = std::min (low, toDb (power (moved, start)));
            high = std::max (high, toDb (power (moved, start)));
        }

        INFO (params::modelNames()[m] << ": held " << lowest << " .. " << highest << " dB, moving " << low << " .. " << high << " dB");
        CHECK (low > lowest - 0.5);
        CHECK (high < highest + 0.5);
    }
}

TEST_CASE ("Auto rises no faster than a hot circuit drains", "[chain][autogain][drivechange]")
{
    // At -90 dBFS no circuit is hot, so the level shows Drive and Auto alone. Drive arrives after 30 ms.
    auto in = input (Signal::tone);
    in.applyGain (std::pow (10.0f, -72.0f / 20.0f));
    const auto at = [] (double ms) { return changeAt + (int) (ms * rate / 1000.0); };

    for (int m = 0; m < numModels; ++m)
    {
        const auto a = with (static_cast<Model> (m), 9.0f, false), b = with (static_cast<Model> (m), 1.0f, false);
        const auto moved = render (in, a, b), held = render (in, b, b);

        const auto rise = toDb (power (moved, at (45.0)) / power (moved, at (35.0)));
        INFO (params::modelNames()[m] << ": rises " << rise << " dB in 10 ms");
        CHECK (rise < 4.5);
        CHECK (std::abs (toDb (power (moved, at (110.0)) / power (held, at (110.0)))) < 0.1);
    }
}

TEST_CASE ("Drive and preset change report", "[.report92]")
{
    for (auto signal : { Signal::tone, Signal::noise })
    {
        const auto in = input (signal);

        for (int m = 0; m < numModels; ++m)
            for (auto [fromDrive, fromSlam, toDrive, toSlam] : { std::tuple { 1.0f, false, 9.0f, false }, { 9.0f, false, 1.0f, false },
                                                                 { 3.0f, false, 3.0f, true }, { 3.0f, true, 3.0f, false },
                                                                 { 9.0f, false, 9.0f, true }, { 9.0f, true, 9.0f, false },
                                                                 { 1.0f, false, 9.0f, true }, { 9.0f, true, 1.0f, false } })
            {
                const auto r = burst (in, with (static_cast<Model> (m), fromDrive, fromSlam), with (static_cast<Model> (m), toDrive, toSlam));
                std::printf ("%s\t%s\t%g%s to %g%s\t%.1f dB at %.0f ms\t%.1f\n", nameOf (signal), params::modelNames()[m].toRawUTF8(),
                             (double) fromDrive, fromSlam ? "+Slam" : "", (double) toDrive, toSlam ? "+Slam" : "", r.db, r.atMs, r.overLimit);
            }

        const auto presets = ui::factoryPresets();
        std::vector<juce::AudioBuffer<float>> held;
        for (const auto& p : presets)
            held.push_back (render (in, settingsFor (p), settingsFor (p)));

        for (size_t a = 0; a < presets.size(); ++a)
            for (size_t b = 0; b < presets.size(); ++b)
                if (a != b)
                {
                    const auto r = burst (in, settingsFor (presets[a]), settingsFor (presets[b]), held[a], held[b]);
                    std::printf ("%s\t%s\t%s\t%.1f dB at %.0f ms\t%.1f\n", nameOf (signal), presets[a].name, presets[b].name, r.db, r.atMs, r.overLimit);
                }
    }
}
