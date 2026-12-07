#include "dsp/drive/DriveStage.h"

#include <algorithm>
#include <cmath>

namespace mulberry::dsp::drive
{

namespace
{
    constexpr double glideMs = 10.0;            // per one-pole
    constexpr double crossfadeMs = 20.0;
    constexpr double tiny = 1.0e-20;

    double dbToGain (double db) noexcept { return std::pow (10.0, db / 20.0); }

    void flush (double& v) noexcept
    {
        if (std::abs (v) < tiny)
            v = 0.0;
    }
}

//==============================================================================
void CircuitStage::prepare (double hostRate, const CircuitShapers& s) noexcept
{
    shapers = &s;
    const auto& f = s.fit;
    dynamic = std::abs (f.biasDepth) > 0.0;
    hasCore = f.hasCore();
    const auto rate = 8.0 * hostRate;
    for (auto& c : channels)
    {
        c.pre = lowShelf (f.shelfGain, f.shelfHz, rate, false);
        c.post = lowShelf (f.shelfGain, f.shelfHz, rate, true);
        c.corePre = lowShelf (f.coreGain, f.coreHz, rate, false);
        c.corePost = lowShelf (f.coreGain, f.coreHz, rate, true);
        c.dc = dcBlock (dcBlockHz, hostRate);
        c.envelope.prepare (f, rate);
    }
    reset();
}

void CircuitStage::reset() noexcept
{
    if (shapers == nullptr)
        return;
    for (auto& c : channels)
    {
        for (auto* filter : { &c.pre, &c.post, &c.corePre, &c.corePost, &c.dc })
            filter->reset();
        c.envelope.env = 0.0;
        c.main.reset (shapers->main, shapers->fit.bias);
    }
    outer.reset();
    mid.reset();
    inner.reset();
}

void CircuitStage::flushTinyStates() noexcept
{
    for (auto& c : channels)
        for (auto* v : { &c.pre.x1, &c.pre.y1, &c.post.x1, &c.post.y1, &c.corePre.x1, &c.corePre.y1, &c.corePost.x1,
                         &c.corePost.y1, &c.dc.x1, &c.dc.y1, &c.envelope.env })
            flush (*v);
}

void CircuitStage::Antialiased::reset (const Shaper& s, double operatingPoint) noexcept
{
    vPrev = 0.0;
    uPrev = operatingPoint;
    antiderivativePrev = s.antiderivative (operatingPoint);
}

double CircuitStage::Antialiased::residual (const Shaper& s, double v, double u) noexcept
{
    // The quotient over the interval between the midpoints around the previous sample is the
    // curve averaged over that sample's span, centred on it. u is the curve's input at the
    // midpoint (v's operating point added).
    const auto antiderivative = s.antiderivative (u);
    const auto d = u - uPrev;
    const auto averaged = std::abs (d) > 1.0e-7 * (1.0 + std::abs (u)) ? (antiderivative - antiderivativePrev) / d
                                                                        : s.value (0.5 * (u + uPrev));
    const auto r = s.normalise (averaged) - vPrev;
    vPrev = v;
    uPrev = u;
    antiderivativePrev = antiderivative;
    return r;
}

double CircuitStage::residual (Channel& c, double x) const noexcept
{
    const auto& f = shapers->fit;
    const auto v = hasCore ? c.corePre.process (c.pre.process (x)) : c.pre.process (x);
    const auto shift = dynamic ? f.biasDepth * c.envelope.next (v) : 0.0;
    const auto r = c.post.process (c.main.residual (shapers->main, v, 0.5 * (c.main.vPrev + v) + f.bias - shift));
    return hasCore ? c.corePost.process (r) : r;
}

void CircuitStage::eightTimes (double qL, double qR, double& rL, double& rR) noexcept
{
    double l0, r0, l1, r1;
    inner.upsample (qL, qR, l0, r0, l1, r1);
    const auto e0 = residual (channels[0], l0), e1 = residual (channels[1], r0);
    const auto o0 = residual (channels[0], l1), o1 = residual (channels[1], r1);
    inner.downsample (e0, e1, o0, o1, rL, rR);
}

void CircuitStage::process (double uL, double uR, double delayedL, double delayedR, double& outL, double& outR) noexcept
{
    auto& [left, right] = channels;
    std::array<double, 4> twice;    // L, R at 2x, in time order
    outer.upsample (uL, uR, twice[0], twice[1], twice[2], twice[3]);
    for (size_t t = 0; t < 4; t += 2)
    {
        std::array<double, 4> four;
        mid.upsample (twice[t], twice[t + 1], four[0], four[1], four[2], four[3]);
        eightTimes (four[0], four[1], four[0], four[1]);
        eightTimes (four[2], four[3], four[2], four[3]);
        mid.downsample (four[0], four[1], four[2], four[3], twice[t], twice[t + 1]);
    }
    double rL, rR;
    outer.downsample (twice[0], twice[1], twice[2], twice[3], rL, rR);
    outL = left.dc.process (delayedL + rL);
    outR = right.dc.process (delayedR + rR);
}

//==============================================================================
DriveStage::DriveStage (const std::array<CircuitTables, numCircuits>& t) : circuits (t)
{
    for (size_t c = 0; c < (size_t) numCircuits; ++c)
        shapers[c].build (circuits[c].fit);
}

void DriveStage::prepare (double sampleRate)
{
    fs = sampleRate;
    glideCoefficient = 1.0 - std::exp (-1.0 / (glideMs * 0.001 * fs));
    for (size_t i = 0; i < stages.size(); ++i)
        stages[i].prepare (fs, shapers[(size_t) stageCircuit[i]]);
    reset();
}

void DriveStage::reset() noexcept
{
    for (auto& s : stages)
        s.reset();
    for (auto* ring : { &dry, &driven })
        for (auto& line : *ring)
            line.fill (0.0);
    ringPos = 0;
    crossfade = 1.0f;
    crossfadeStep = 0.0f;
    knobA = knobB = 0.0;
    resting = true;
    gains = gainsAt (0.0);
}

void DriveStage::snapTo (float knob, Circuit circuit) noexcept
{
    reset();
    stageCircuit[(size_t) current] = circuit;
    stages[(size_t) current].prepare (fs, shapers[(size_t) circuit]);
    knobA = knobB = std::clamp ((double) knob, 0.0, (double) knobMax);
    resting = knobB <= 0.0;
    gains = gainsAt (knobB);
}

DriveStage::Gains DriveStage::gainsAt (double knob) const noexcept
{
    Gains g;
    g.drive = dbToGain (knobToDb ((float) knob));
    g.fade = fadeFor ((float) knob);
    for (size_t i = 0; i < stages.size(); ++i)
        g.makeUp[i] = dbToGain (makeUpDbAt (circuits[(size_t) stageCircuit[i]].makeUpDb, (float) knob));
    return g;
}

void DriveStage::startCrossfade (Circuit circuit) noexcept
{
    const auto other = (size_t) (1 - current);
    stageCircuit[other] = circuit;
    stages[other].prepare (fs, shapers[(size_t) circuit]);
    crossfade = 0.0f;
    crossfadeStep = (float) (1.0 / (crossfadeMs * 0.001 * fs));
    gains = gainsAt (knobB);
}

void DriveStage::process (float* left, float* right, int numSamples, float knob, Circuit circuit) noexcept
{
    constexpr int mask = ringSize - 1;
    const auto target = std::clamp ((double) knob, 0.0, (double) knobMax);

    if (circuit != stageCircuit[(size_t) current] && crossfade >= 1.0f)
    {
        if (resting)
        {
            stageCircuit[(size_t) current] = circuit;
            stages[(size_t) current].prepare (fs, shapers[(size_t) circuit]);
            gains = gainsAt (knobB);
        }
        else
        {
            startCrossfade (circuit);
        }
    }

    // At Drive 0 the circuits rest and the input only takes the stage's delay.
    if (target <= 0.0 && knobB < 1.0e-7)
    {
        if (! resting)
        {
            for (auto& s : stages)
                s.reset();
            knobA = knobB = 0.0;
            crossfade = 1.0f;
            resting = true;
            gains = gainsAt (0.0);
        }

        for (int k = 0; k < numSamples; ++k)
        {
            const auto from = (ringPos - latencySamples) & mask;
            dry[0][(size_t) ringPos] = left[k];
            dry[1][(size_t) ringPos] = right[k];
            // The driven line keeps running, so a circuit waking up has its linear part at once.
            driven[0][(size_t) ringPos] = gains.drive * left[k];
            driven[1][(size_t) ringPos] = gains.drive * right[k];
            left[k] = (float) dry[0][(size_t) from];
            right[k] = (float) dry[1][(size_t) from];
            ringPos = (ringPos + 1) & mask;
        }
        return;
    }
    resting = false;

    const auto gliding = [&] { return std::abs (knobB - target) > 1.0e-6 || std::abs (knobA - target) > 1.0e-6; };
    if (! gliding())
    {
        knobA = knobB = target;
        gains = gainsAt (target);
    }

    for (int k = 0; k < numSamples; ++k)
    {
        if (gliding())
        {
            knobA += (target - knobA) * glideCoefficient;
            knobB += (knobA - knobB) * glideCoefficient;
            gains = gainsAt (knobB);
        }

        const double x0 = left[k], x1 = right[k];
        const auto from = (ringPos - latencySamples) & mask;
        dry[0][(size_t) ringPos] = x0;
        dry[1][(size_t) ringPos] = x1;
        driven[0][(size_t) ringPos] = gains.drive * x0;
        driven[1][(size_t) ringPos] = gains.drive * x1;

        double s0, s1;
        stages[(size_t) current].process (gains.drive * x0, gains.drive * x1, driven[0][(size_t) from], driven[1][(size_t) from], s0, s1);
        s0 *= gains.makeUp[(size_t) current];
        s1 *= gains.makeUp[(size_t) current];

        if (crossfade < 1.0f)
        {
            const auto other = (size_t) (1 - current);
            double t0, t1;
            stages[other].process (gains.drive * x0, gains.drive * x1, driven[0][(size_t) from], driven[1][(size_t) from], t0, t1);
            crossfade = std::min (1.0f, crossfade + crossfadeStep);
            const auto e = (double) (crossfade * crossfade * (3.0f - 2.0f * crossfade));
            s0 += e * (t0 * gains.makeUp[other] - s0);
            s1 += e * (t1 * gains.makeUp[other] - s1);
            if (crossfade >= 1.0f)
            {
                stages[(size_t) current].reset();
                current = (int) other;
            }
        }

        const auto d0 = dry[0][(size_t) from], d1 = dry[1][(size_t) from];
        left[k] = (float) (d0 + gains.fade * (s0 - d0));
        right[k] = (float) (d1 + gains.fade * (s1 - d1));
        ringPos = (ringPos + 1) & mask;
    }

    for (auto& s : stages)
        s.flushTinyStates();
}

} // namespace mulberry::dsp::drive
