// The DAHDSR against its closed forms (../../src/dsp/engine/NOTES.md, Envelopes): each segment
// within 10⁻⁹, the curves at −1, 0, +1, c = +1 equal to the overshoot form, exact arrival, time
// changes that bend without a step, ENV 1's floors and smoother, and the velocity scalings.

#include "VoiceHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

using namespace agate::voice;
using namespace agate::voice::testing;

namespace
{
    constexpr double fs = 48000.0;

    /** a + (b − a)·(1 − e^(−κu))/(1 − e^(−κ)), κ = c·ln 1001, u = t/T. */
    double closedForm (double a, double b, double c, double u)
    {
        const auto kappa = c * std::log (1001.0);
        if (std::abs (kappa) < 1.0e-12)
            return a + (b - a) * u;
        return a + (b - a) * (1.0 - std::exp (-kappa * u)) / (1.0 - std::exp (-kappa));
    }

    Envelope::Times times (double delay, double attack, double hold, double decay, double release)
    {
        return { delay * fs, attack * fs, hold * fs, decay * fs, release * fs };
    }
} // namespace

TEST_CASE ("Envelope: every segment follows its closed form within 1e-9", "[envelope]")
{
    const auto c = GENERATE (-1.0, -0.5, 0.0, 0.5, 1.0);
    const double delay = 0.01, attack = 0.05, hold = 0.02, decay = 0.08, release = 0.06, sustain = 0.3;

    Envelope e;
    e.start (0.0, times (delay, attack, hold, decay, release), sustain, { c, c, c });

    const auto nd = (int) std::lround (delay * fs), na = (int) std::lround (attack * fs);
    const auto nh = (int) std::lround (hold * fs), ny = (int) std::lround (decay * fs);
    auto worst = 0.0;

    for (int n = 0; n < nd; ++n)
    {
        REQUIRE (juce::exactlyEqual (e.next(), 0.0));
        REQUIRE (e.currentStage() == (n + 1 < nd ? Envelope::Stage::delay : Envelope::Stage::attack));
    }

    for (int n = 1; n <= na; ++n)
        worst = std::max (worst, std::abs (e.next() - closedForm (0.0, 1.0, c, (double) n / na)));
    REQUIRE (juce::exactlyEqual (e.get(), 1.0));

    for (int n = 1; n <= nh; ++n)
        REQUIRE (juce::exactlyEqual (e.next(), 1.0));

    for (int n = 1; n <= ny; ++n)
        worst = std::max (worst, std::abs (e.next() - closedForm (1.0, sustain, c, (double) n / ny)));
    REQUIRE (juce::exactlyEqual (e.get(), sustain));
    REQUIRE (e.currentStage() == Envelope::Stage::sustain);

    for (int n = 0; n < 1000; ++n)
        REQUIRE (juce::exactlyEqual (e.next(), sustain));

    e.release();
    const auto nr = (int) std::lround (release * fs);
    for (int n = 1; n <= nr; ++n)
        worst = std::max (worst, std::abs (e.next() - closedForm (sustain, 0.0, c, (double) n / nr)));

    REQUIRE (juce::exactlyEqual (e.get(), 0.0));
    REQUIRE (e.finished());
    INFO ("curve " << c << ": worst deviation " << worst);
    REQUIRE (worst < 1.0e-9);
}

TEST_CASE ("Envelope: c = +1 is the overshoot form, arriving with 0.1 % of its starting slope", "[envelope]")
{
    // b + (a − b)·((1 + r)·e^(−t/τ) − r), r = 0.001, τ = T / ln ((1 + r)/r).
    const double T = 0.25, r = 0.001, tau = T / std::log ((1.0 + r) / r);
    Envelope e;
    e.start (1.0, times (0, 0, 0, T, T), 0.0, { 0.0, 1.0, 1.0 });
    e.next();      // the attack from 1 to 1 takes its one sample

    const auto n = (int) std::lround (T * fs);
    auto worst = 0.0, previous = 1.0, firstStep = 0.0, lastStep = 0.0;
    for (int i = 1; i <= n; ++i)
    {
        const auto v = e.next();
        worst = std::max (worst, std::abs (v - ((1.0 + r) * std::exp (-(double) i / fs / tau) - r)));
        if (i == 1)
            firstStep = previous - v;
        lastStep = previous - v;
        previous = v;
    }

    REQUIRE (worst < 1.0e-9);
    REQUIRE (juce::exactlyEqual (e.get(), 0.0));
    REQUIRE (lastStep / firstStep < 0.0011);
    REQUIRE (lastStep / firstStep > 0.0009);
}

TEST_CASE ("Envelope: zero times jump at the first sample; delay and hold of 0 take none", "[envelope]")
{
    Envelope e;
    e.start (0.0, times (0, 0, 0, 0, 0), 0.4, { 0.0, 1.0, 1.0 });
    REQUIRE (juce::exactlyEqual (e.next(), 1.0));      // attack 0
    REQUIRE (juce::exactlyEqual (e.next(), 0.4));      // decay 0
    REQUIRE (e.currentStage() == Envelope::Stage::sustain);
    e.release();
    REQUIRE (juce::exactlyEqual (e.next(), 0.0));
    REQUIRE (e.finished());
}

TEST_CASE ("Envelope: sustain 1 makes the decay a no-op, exactly 1", "[envelope]")
{
    Envelope e;
    e.start (0.0, times (0, 0, 0, 0.5, 0.15), 1.0, { 0.0, 1.0, 1.0 });

    for (int i = 0; i < 48000; ++i)
        REQUIRE (juce::exactlyEqual (e.next(), 1.0));

    REQUIRE (e.currentStage() == Envelope::Stage::sustain);
    REQUIRE (e.stationary());
}

TEST_CASE ("Envelope: release from any stage starts at the level reached", "[envelope]")
{
    const auto stopAt = GENERATE (Envelope::Stage::delay, Envelope::Stage::attack, Envelope::Stage::hold,
                                  Envelope::Stage::decay, Envelope::Stage::sustain);
    Envelope e;
    e.start (0.0, times (0.01, 0.02, 0.01, 0.05, 0.03), 0.5, { 0.0, 1.0, 1.0 });

    while (e.currentStage() != stopAt)
        e.next();
    for (int i = 0; i < 100; ++i)
        e.next();

    const auto from = e.get();
    e.release();
    const auto n = (int) std::lround (0.03 * fs);
    auto worst = 0.0;
    for (int i = 1; i <= n; ++i)
        worst = std::max (worst, std::abs (e.next() - closedForm (from, 0.0, 1.0, (double) i / n)));

    REQUIRE (worst < 1.0e-9);
    REQUIRE (e.finished());
}

TEST_CASE ("Envelope: a time change mid-segment bends the curve without a step", "[envelope]")
{
    const auto c = GENERATE (-1.0, 0.0, 1.0);
    Envelope e;
    e.start (0.0, times (0, 0.1, 0, 0.1, 0.1), 0.0, { c, c, c });

    // Half the attack, then double its time: the level goes on from where it was and the rest takes
    // the new time: arrival at 0.05 + 0.5·0.2 s.
    const auto half = (int) std::lround (0.05 * fs);
    for (int i = 0; i < half; ++i)
        e.next();

    const auto before = e.get();
    const auto lastStep = before - closedForm (0.0, 1.0, c, (double) (half - 1) / (0.1 * fs));
    e.setTimes (times (0, 0.2, 0, 0.1, 0.1));
    const auto after = e.next();

    // The step across the change is the curve's own slope at the new rate, never a jump.
    REQUIRE (std::abs (after - before) <= std::abs (lastStep) * 1.0001);

    int samples = half + 1;
    while (e.currentStage() == Envelope::Stage::attack)
    {
        e.next();
        ++samples;
    }
    REQUIRE (std::abs (samples - (half + (int) std::lround (0.1 * fs))) <= 1);
}

TEST_CASE ("Envelope: a sustain change ramps over one tick", "[envelope]")
{
    Envelope e;
    e.start (0.0, times (0, 0, 0, 0, 0.1), 0.5, { 0.0, 1.0, 1.0 });
    e.next();
    e.next();
    REQUIRE (juce::exactlyEqual (e.get(), 0.5));

    e.setSustain (0.9, false);
    for (int i = 1; i <= Envelope::sustainRampSamples; ++i)
        REQUIRE (std::abs (e.next() - (0.5 + 0.4 * i / Envelope::sustainRampSamples)) < 1.0e-12);

    REQUIRE (juce::exactlyEqual (e.get(), 0.9));
    REQUIRE (e.stationary());
}

TEST_CASE ("Envelope: ENV 1's decay and release are floored at 2 ms, ENV 2's are not", "[envelope][voice]")
{
    VoiceRig rig;
    rig.control.envelopes[0].decay = 0.0f;
    rig.control.envelopes[0].sustain = 0.0f;
    rig.control.envelopes[1] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    rig.start();

    const auto x = constant (1.0f, 480);
    Samples l, r;
    rig.runMono (x, l, r);

    // ENV 1: attack 0, then a 2 ms decay (96 samples) to 0, its two-pole 0.5 ms smoother after it.
    REQUIRE (juce::exactlyEqual (l[0], 1.0f));
    REQUIRE (l[48] > 0.05f);
    REQUIRE (l[300] < 1.0e-3f);
    REQUIRE (juce::exactlyEqual (rig.voice.envelope (1).get(), 0.0));       // ENV 2's zero decay took one sample
}

TEST_CASE ("Envelope: ENV 1's output passes two 0.5 ms one-poles that start at its first value", "[envelope][voice]")
{
    VoiceRig rig;
    rig.control.envelopes[0] = { 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.002f };
    rig.start();

    const auto x = constant (1.0f, 64);
    Samples l, r;
    rig.runMono (x, l, r);
    REQUIRE (juce::exactlyEqual (l[0], 1.0f));         // the smoother starts at 1, not at 0
    REQUIRE (juce::exactlyEqual (l[63], 1.0f));

    rig.voice.release();
    const auto n = 96 + 48 * 10;
    const auto tail = constant (1.0f, n);
    rig.runMono (tail, l, r);

    // Compare with the release's closed form through two one-poles of τ = 0.5 ms in series.
    const auto a = 1.0 - std::exp (-1.0 / (0.0005 * fs));
    double first = 1.0, smooth = 1.0, worst = 0.0;
    for (int i = 1; i <= n; ++i)
    {
        const auto env = i <= 96 ? closedForm (1.0, 0.0, 1.0, i / 96.0) : 0.0;
        first += (env - first) * a;
        smooth += (first - smooth) * a;
        if (smooth < env1EndLevel && i > 96)
            break;
        worst = std::max (worst, std::abs ((double) l[(size_t) i - 1] - smooth));
    }
    REQUIRE (worst < 1.0e-6);
    REQUIRE (rig.voice.ended());
}

TEST_CASE ("Envelope: velocity scales ENV 1's source by the engine's gain, ENV 2 by 1 - s*(1 - v)", "[envelope][matrix]")
{
    VoiceRig rig;
    rig.instrument.voice.env[1].velocity = 0.5f;
    rig.control.envelopes[1] = { 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 0.15f };
    rig.note.velocity = 0.4f;
    rig.ampVelocityGain = 0.16f;

    // ENV 2 → Level (gain factor, +1 at a source of 1) reads 1 − 0.5·(1 − 0.4) = 0.7 at sustain.
    agate::engine::MatrixSlot slot;
    slot.source.source = agate::engine::ModSource::env2;
    slot.target = agate::engine::ModTarget::level;
    slot.amount = 1.0f;
    rig.instrument.matrix.push_back (slot);
    rig.recompile();
    rig.start();

    const auto x = constant (0.0f, 32);
    Samples l, r;
    rig.runMono (x, l, r);
    REQUIRE (std::abs (rig.sums[agate::engine::ModTarget::level] - 0.7f) < 1.0e-6f);
    REQUIRE (std::abs (rig.voice.amplitudeEnvelope() - 0.16f) < 1.0e-7f);
}

TEST_CASE ("Envelope: advancing many samples at once lands where per-sample advancing does", "[envelope]")
{
    // ENV 2 and 3 advance by a tick's samples at once (NOTES.md, Envelopes); the stages, curves,
    // a time change, a sustain ramp and the release must agree with next() at every tick.
    const auto c = GENERATE (-1.0, -0.3, 0.0, 0.7, 1.0);
    const auto step = GENERATE (1, 7, 16, 64);
    const auto t = times (0.003, 0.021, 0.004, 0.033, 0.017);

    Envelope single, many;
    single.start (0.0, t, 0.4, { c, c, c });
    many.start (0.0, t, 0.4, { c, c, c });

    const auto total = (int) (0.12 * fs);
    auto worst = 0.0;

    // Each change lands at the first tick at or after its sample.
    auto at = [&step] (int done, int sample) { return done >= sample && done - step < sample; };

    for (int done = 0; done < total; done += step)
    {
        if (at (done, 960))
        {
            const auto slower = times (0.003, 0.03, 0.004, 0.05, 0.017);
            single.setTimes (slower);
            many.setTimes (slower);
        }

        if (at (done, 3200))
        {
            single.setSustain (0.6, false);
            many.setSustain (0.6, false);
        }

        if (at (done, 4160))
        {
            single.release();
            many.release();
        }

        for (int i = 0; i < step; ++i)
            single.next();
        many.advance (step);

        INFO ("curve " << c << ", step " << step << ", sample " << done + step);
        REQUIRE (single.currentStage() == many.currentStage());
        worst = std::max (worst, std::abs (single.get() - many.get()));
    }

    INFO ("curve " << c << ", step " << step << ": worst " << worst);
    REQUIRE (worst < 1.0e-9);
    REQUIRE (many.finished());
}
