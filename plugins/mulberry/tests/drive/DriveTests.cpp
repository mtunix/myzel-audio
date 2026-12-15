#include "dsp/drive/DriveStage.h"
#include "support/EchoAnalysis.h"

#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cmath>
#include <functional>
#include <cstdint>

using namespace mulberry;
using namespace mulberry::dsp::drive;
using namespace mulberry::analysis;

namespace
{
    constexpr double fs = 48000.0;
    constexpr std::array circuits { Circuit::desk, Circuit::classA, Circuit::valve };

    using KnobAt = std::function<float (size_t)>;

    Stereo run (DriveStage& stage, const Stereo& in, const KnobAt& knob, Circuit c, int block = 64,
                const std::function<Circuit (size_t)>& circuitAt = {})
    {
        auto out = in;
        for (size_t pos = 0; pos < in.left.size(); pos += (size_t) block)
        {
            const auto n = (int) std::min<size_t> ((size_t) block, in.left.size() - pos);
            stage.process (out.left.data() + pos, out.right.data() + pos, n, knob (pos), circuitAt ? circuitAt (pos) : c);
        }
        return out;
    }

    Stereo run (DriveStage& stage, const Stereo& in, float knob, Circuit c)
    {
        stage.snapTo (knob, c);
        return run (stage, in, [knob] (size_t) { return knob; }, c);
    }

    /** The stage's tables with the make-up at 0 dB: what the circuit itself does. */
    std::array<CircuitTables, numCircuits> withoutMakeUp()
    {
        auto t = tables;
        for (auto& c : t)
            c.makeUpDb.fill (0.0f);
        return t;
    }

    double harmonicDb (const std::vector<float>& y, size_t from, size_t n, double f, double rate, int k)
    {
        return toDb (toneAmplitude (y, from, n, f * k, rate));
    }
}

TEST_CASE ("Drive: at 0 the input only takes the stage's delay, bit for bit", "[drive]")
{
    const auto noise = pinkProgramme (fs, 1.0);
    for (const auto c : circuits)
    {
        DriveStage stage;
        stage.prepare (fs);
        const auto out = run (stage, noise, 0.0f, c);
        for (size_t i = 0; i < noise.left.size(); ++i)
        {
            const auto expected = i < (size_t) DriveStage::latencySamples ? 0.0f : noise.left[i - DriveStage::latencySamples];
            if (std::bit_cast<std::uint32_t> (out.left[i]) != std::bit_cast<std::uint32_t> (expected))
            {
                INFO (circuitName (c) << ", sample " << i);
                FAIL ("Drive 0 is not a pure delay");
            }
        }
    }
}

TEST_CASE ("Drive: the circuit lines up with the dry path, latencySamples late", "[drive]")
{
    // A quiet 5 kHz tone at Drive 0.5 (half dry, half circuit): the circuit is linear there, so
    // any misalignment between the two paths shows as a residual against one delayed copy.
    const auto in = sine (5000.0, fs, 0.5, fromDb (-50.0), 0.0);
    for (const auto c : circuits)
    {
        DriveStage stage;
        stage.prepare (fs);
        const auto out = run (stage, in, 0.5f, c);
        const auto errorAt = [&] (int lag)
        {
            const auto from = (size_t) (0.25 * fs);
            double xy = 0.0, xx = 0.0;
            for (size_t i = from; i < out.left.size(); ++i)
            {
                xy += (double) out.left[i] * in.left[i - (size_t) lag];
                xx += (double) in.left[i - (size_t) lag] * in.left[i - (size_t) lag];
            }
            const auto g = xy / xx;
            double e = 0.0, yy = 0.0;
            for (size_t i = from; i < out.left.size(); ++i)
            {
                const auto d = (double) out.left[i] - g * in.left[i - (size_t) lag];
                e += d * d;
                yy += (double) out.left[i] * out.left[i];
            }
            return 10.0 * std::log10 (e / yy);
        };
        INFO (circuitName (c) << ": residual " << errorAt (DriveStage::latencySamples) << " dB at the latency, "
                              << errorAt (DriveStage::latencySamples + 1) << " dB a sample later");
        CHECK (errorAt (DriveStage::latencySamples) < -50.0);
        CHECK (errorAt (DriveStage::latencySamples - 1) > -20.0);
        CHECK (errorAt (DriveStage::latencySamples + 1) > -20.0);
    }
}

TEST_CASE ("Drive: the tabulated curve and its antiderivative match the fit", "[drive]")
{
    const auto check = [] (const char* what, const Shaper& shaper, const std::function<double (double)>& curve)
    {
        double worstValue = 0.0, worstSlope = 0.0;
        for (double u = -1500.0; u <= 1500.0; u += u > -8.0 && u < 8.0 ? 0.00137 : 0.0731)
        {
            worstValue = std::max (worstValue, std::abs (shaper.value (u) - curve (u)));
            constexpr double h = 1.0e-3;
            const auto slope = (shaper.antiderivative (u + h) - shaper.antiderivative (u - h)) / (2.0 * h);
            worstSlope = std::max (worstSlope, std::abs (slope - shaper.value (u)));
        }
        INFO (what << ": value error " << worstValue << ", antiderivative slope error " << worstSlope);
        CHECK (worstValue < 1.0e-6);
        CHECK (worstSlope < 1.0e-5);
    };
    for (const auto c : circuits)
    {
        const auto& f = tables[(size_t) c].fit;
        CircuitShapers shapers;
        shapers.build (f);
        INFO (circuitName (c));
        check ("curve", shapers.main, [&f] (double u) { return rawShape (f, u); });
    }
}

TEST_CASE ("Drive: silence in, silence out, at any setting", "[drive]")
{
    const auto silence = Stereo::silence ((size_t) fs, fs);
    for (const auto c : circuits)
        for (const auto knob : { 0.3f, 5.0f, 10.0f })
        {
            DriveStage stage;
            stage.prepare (fs);
            const auto out = run (stage, silence, knob, c);
            INFO (circuitName (c) << " at Drive " << knob);
            CHECK (! (peak (out.left) > 0.0));
            CHECK (! (peak (out.right) > 0.0));
        }
}

TEST_CASE ("Drive: the stage at 48 kHz matches the fitted model at 192 kHz", "[drive]")
{
    // The make-up left out, Drive 5 (+15 dB) and 10 (+36 dB) into each circuit: the fundamental
    // and the 2nd and 3rd harmonics of a 1 kHz tone at -12 dBFS.
    constexpr double f0 = 1000.0, hi = 192000.0;
    for (const auto c : circuits)
        for (const auto knob : { 5.0f, 10.0f })
        {
            const auto gain = fromDb (knobToDb (knob));
            DriveStage stage (withoutMakeUp());
            stage.prepare (fs);
            const auto out = run (stage, sine (f0, fs, 1.0, fromDb (-12.0), 0.01), knob, c);

            ContinuousModel model;
            model.prepare (hi, tables[(size_t) c].fit);
            const auto ref = sine (f0, hi, 1.0, fromDb (-12.0) * gain, 0.01);
            std::vector<float> y (ref.left.size());
            for (size_t i = 0; i < y.size(); ++i)
                y[i] = (float) (model.process (ref.left[i]) / gain);

            for (const int k : { 1, 2, 3 })
            {
                const auto stageDb = harmonicDb (out.left, (size_t) (0.5 * fs), (size_t) (0.4 * fs), f0, fs, k) - knobToDb (knob);
                const auto modelDb = harmonicDb (y, (size_t) (0.5 * hi), (size_t) (0.4 * hi), f0, hi, k);
                const auto fundamental = harmonicDb (y, (size_t) (0.5 * hi), (size_t) (0.4 * hi), f0, hi, 1);
                INFO (circuitName (c) << " at Drive " << knob << ", harmonic " << k << ": stage " << stageDb << " dB, model " << modelDb << " dB");
                if (modelDb - fundamental > -60.0)
                    CHECK (std::abs (stageDb - modelDb) < 0.5);
            }
        }
}

TEST_CASE ("Drive: a change of circuit or a jump of the knob does not click", "[drive]")
{
    // -60 dBFS: the circuits are linear there, so the third difference shows any step.
    const auto in = sine (330.0, fs, 1.5, fromDb (-60.0), 0.0);
    const auto change = (size_t) (0.75 * fs);

    const auto from = (size_t) (0.25 * fs);
    const auto output = [&] (const KnobAt& knob, const std::function<Circuit (size_t)>& circuitAt)
    {
        DriveStage stage;
        stage.prepare (fs);
        stage.snapTo (knob (0), circuitAt (0));
        return run (stage, in, knob, circuitAt (0), 64, circuitAt).left;
    };
    const auto crest = [&] (const KnobAt& knob, const std::function<Circuit (size_t)>& circuitAt)
    {
        return clickCrestDb (output (knob, circuitAt), (std::int64_t) from);
    };
    const auto steadyOut = output ([] (size_t) { return 5.0f; }, [] (size_t) { return Circuit::desk; });
    REQUIRE (sounds (steadyOut, from));
    const auto steady = clickCrestDb (steadyOut, (std::int64_t) from);

    const auto circuitChange = crest ([] (size_t) { return 5.0f; },
                                      [&] (size_t pos) { return pos < change ? Circuit::desk : Circuit::valve; });
    const auto jumpUp = crest ([&] (size_t pos) { return pos < change ? 0.0f : 10.0f; }, [] (size_t) { return Circuit::classA; });
    const auto jumpDown = crest ([&] (size_t pos) { return pos < change ? 10.0f : 0.0f; }, [] (size_t) { return Circuit::classA; });
    INFO ("crest steady " << steady << " dB, circuit change " << circuitChange << " dB, 0 -> 10 " << jumpUp << " dB, 10 -> 0 " << jumpDown << " dB");
    CHECK (circuitChange <= std::max (-60.0, steady + 3.0));
    CHECK (jumpUp <= std::max (-60.0, steady + 3.0));
    CHECK (jumpDown <= std::max (-60.0, steady + 3.0));
}

TEST_CASE ("Drive: the dB of sessions before the knob converts to it", "[drive]")
{
    CHECK (std::abs (knobFromLegacyDb (-6.0f)) < 1.0e-6f);
    CHECK (std::abs (knobFromLegacyDb (-12.0f)) < 1.0e-6f);
    CHECK (std::abs (knobFromLegacyDb (6.0f) - 12.0f / 4.2f) < 1.0e-5f);
    CHECK (std::abs (knobFromLegacyDb (24.0f) - 30.0f / 4.2f) < 1.0e-5f);
    CHECK (std::abs (knobToDb (knobFromLegacyDb (10.0f)) - 10.0f) < 1.0e-5f);
}
