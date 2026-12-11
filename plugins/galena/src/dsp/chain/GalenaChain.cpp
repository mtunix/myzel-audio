#include "dsp/chain/GalenaChain.h"

#include "dsp/chain/EngineDesign.h"

#include "common/dsp/Filters.h"
#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace galena::dsp
{

using myzel::dsp::isExactly;

namespace
{
    int samplesFor (double seconds, double rate) noexcept { return std::max (1, (int) std::lround (seconds * rate)); }

    /** Finite samples up to ±maxInput pass bit for bit; beyond, the resamplers would overflow. */
    float sanitise (float x) noexcept
    {
        if (std::abs (x) <= GalenaChain::maxInput)
            return x;
        return std::isnan (x) ? 0.0f : std::copysign (GalenaChain::maxInput, x);
    }

    /** a + w (b − a), exactly a at w = 0 and exactly b at w = 1. */
    float blend (float a, float b, float w) noexcept
    {
        return w <= 0.0f ? a : (w >= 1.0f ? b : a + w * (b - a));
    }
}

void DcBlock::prepare (double rate, double cutoffHz) noexcept
{
    const auto g = myzel::dsp::prewarp (cutoffHz, rate);
    gain = g / (1.0 + g);
}

void Glide::prepare (double rate)
{
    ramp.reset (rate, GalenaChain::ceilingSeconds);
    window.assign ((size_t) std::max (1, samplesFor (GalenaChain::ceilingRoundSeconds, rate)), 1.0f);
    jumpTo (1.0f);
}

void Glide::jumpTo (float value) noexcept
{
    ramp.setCurrentAndTargetValue (value);
    smoothed = value;
    std::fill (window.begin(), window.end(), value);
    sum = (double) value * (double) window.size();
    same = (int) window.size();
}

float Glide::next() noexcept
{
    // JUCE's float multiplicative ramp drifts past its target before it lands (up to 2·10⁻⁴ relative at 192 kHz).
    const auto target = ramp.getTargetValue();
    auto value = ramp.getNextValue();
    value = smoothed <= target ? std::min (value, target) : std::max (value, target);
    smoothed = value;

    // The ramp starts and stops with a step in slope, which the engines' interpolation of c and the
    // host-rate gain would read differently (NOTES.md, Ceiling automation); averaged over 1 ms it
    // bends instead. Settled, it is the ramp's value exactly.
    const auto length = window.size();
    same = isExactly (value, window[(at + length - 1) % length]) ? same + 1 : 1;
    sum += (double) value - (double) window[at];
    window[at] = value;
    at = (at + 1) % length;

    if (same >= (int) length)
    {
        same = (int) length;
        sum = (double) value * (double) length;
        return value;
    }
    return (float) (sum / (double) length);
}

GalenaChain::GalenaChain()
{
    for (int f = 0; f < numOversamplingFilters; ++f)
        for (int i = 0; i < numOversamplingFactors; ++i)
            engines[(size_t) f][(size_t) i] = std::make_unique<Engine> (static_cast<OversamplingFilter> (f), i);
}

GalenaChain::~GalenaChain() = default;

int GalenaChain::latencySamples (OversamplingFilter f, double rate)
{
    return design::latencySamples (f, rate);
}

float GalenaChain::gainFor (float db) noexcept
{
    return isExactly (db, 0.0) ? 1.0f : std::pow (10.0f, db / 20.0f);
}

float GalenaChain::ceilingFor (float db) noexcept
{
    return gainFor (std::min (db, 0.0f));
}

float GalenaChain::effectiveCeilingFor (float ceilingDb, float inputDb) noexcept
{
    return quotientCeiling (ceilingFor (ceilingDb), gainFor (inputDb));
}

float GalenaChain::quotientCeiling (float c, float g) noexcept
{
    // One step always suffices: it takes c' below c / g, so the product rounds to c at most. Never at g = 1.
    const auto quotient = c / g;
    return quotient * g > c ? std::nextafter (quotient, 0.0f) : quotient;
}

void GalenaChain::prepare (double rate, int /*maximumBlockSize*/, int numChannels)
{
    sampleRate = rate;
    channels = std::clamp (numChannels, 1, 2);

    const auto top = design::maxFactorIndex (rate);
    for (int f = 0; f < numOversamplingFilters; ++f)
    {
        const auto filterType = static_cast<OversamplingFilter> (f);
        latencies[(size_t) f] = design::latencySamples (filterType, rate);
        assert (latencies[(size_t) f] <= historyLength);

        for (int i = 0; i <= top; ++i)
        {
            auto& e = *engines[(size_t) f][(size_t) i];
            if (! e.isPrepared())
                e.prepare (maxChunk);
            e.setPlan (design::planFor (filterType, i, rate));
            warmUps[(size_t) f][(size_t) i] = design::warmUpSamples (filterType, i);
        }
    }

    scratch.allocate (maxChunk * oversamplingFactor (numOversamplingFactors - 1));

    const auto span = (size_t) (historyLength + maxChunk);
    for (size_t c = 0; c < 2; ++c)
    {
        input[c].assign (span, 0.0f);
        dry[c].assign (span, 0.0f);
        for (auto* v : { &wet[c], &wetOther[c], &delta[c], &deltaOther[c], &before[c], &after[c] })
            v->assign ((size_t) maxChunk, 0.0f);
    }
    for (auto* v : { &ceilings, &inputGains, &clipCeilings })
        v->assign (span, 1.0f);
    modeWeights.assign ((size_t) maxChunk + 1, 1.0f);
    for (auto* v : { &warmWeights, &gains, &deltaWeights, &bypassWeights, &levels, &engineWeights })
        v->assign ((size_t) maxChunk, 0.0f);

    for (auto* f : { &engineFade, &modeFade, &warmFade, &deltaFade, &autoGainFade, &bypassFade })
        f->setLength (samplesFor (fadeSeconds, rate));
    latencyLevel.setLength (samplesFor (latencyFadeSeconds, rate));
    outputGain.setTime (outputPoleMs, rate);
    ceilingGlide.prepare (rate);
    inputGlide.prepare (rate);

    for (auto& b : blocker)
        b.prepare (rate);
    for (auto& b : deltaBlocker)
        b.prepare (rate);

    scope.prepare (rate, channels);
    prepared = true;
    reset();
}

void GalenaChain::reset() noexcept
{
    primed = false;
}

Engine& GalenaChain::engineFor (OversamplingFilter f, int factorIndex) noexcept
{
    return *engines[(size_t) f][(size_t) design::effectiveFactorIndex (factorIndex, sampleRate)];
}

int GalenaChain::requestedFactor (const ChainSettings& s) const noexcept
{
    return s.offline ? s.oversampling.render : s.oversampling.live;
}

void GalenaChain::prime (const ChainSettings& s) noexcept
{
    filter = s.oversampling.filter;
    latency = latencies[(size_t) filter];

    active = &engineFor (filter, requestedFactor (s));
    active->reset();
    outgoing = incoming = nullptr;
    incomingWarm = activeWarm = deltaWarm = 0;
    engineFade.jumpTo (true);
    latencyLevel.jumpTo (true);

    mode = previousMode = s.mode;
    modeFade.jumpTo (true);
    modeWeight = 1.0f;
    warmFade.jumpTo (mode == Mode::warm);

    // From silence every path starts together, so Delta needs no warm-up.
    deltaRunning = s.delta;
    deltaFade.jumpTo (s.delta);
    autoGainFade.jumpTo (s.autoGain);
    bypassFade.jumpTo (s.bypass);
    outputGain.jumpTo (gainFor (s.outputDb));

    const auto c = ceilingFor (s.ceilingDb), g = gainFor (s.inputDb);
    ceilingGlide.jumpTo (c);
    inputGlide.jumpTo (g);
    std::fill (ceilings.begin(), ceilings.end(), c);
    std::fill (inputGains.begin(), inputGains.end(), g);
    std::fill (clipCeilings.begin(), clipCeilings.end(), quotientCeiling (c, g));

    for (size_t ch = 0; ch < 2; ++ch)
    {
        std::fill (input[ch].begin(), input[ch].end(), 0.0f);
        std::fill (dry[ch].begin(), dry[ch].end(), 0.0f);
        blocker[ch].reset();
        deltaBlocker[ch].reset();
    }

    primed = true;
}

void GalenaChain::selectEngine (const ChainSettings& s) noexcept
{
    auto& target = engineFor (filter, requestedFactor (s));

    if (&target == active)
    {
        incoming = nullptr;
        return;
    }

    // A crossfade that runs finishes first; then the next switch starts from where it landed.
    if (outgoing != nullptr || incoming == &target)
        return;

    incoming = &target;
    incoming->reset();
    incomingWarm = warmUps[(size_t) filter][(size_t) target.factorIndex()];
    if (incomingWarm <= 0)
        promoteIncoming();
}

void GalenaChain::promoteIncoming() noexcept
{
    outgoing = active;
    active = incoming;
    incoming = nullptr;
    engineFade.jumpTo (false);
    engineFade.moveTo (true);
}

void GalenaChain::process (float* const* io, int numChannels, int numSamples, const ChainSettings& s) noexcept
{
    numChannels = std::min (numChannels, 2);
    if (! prepared || numSamples <= 0 || numChannels <= 0)
        return;

    if (! primed)
        prime (s);

    auto enginesRun = 1;
    for (int offset = 0; offset < numSamples;)
    {
        decide (s);
        enginesRun = std::max (enginesRun, outgoing != nullptr || incoming != nullptr ? 2 : 1);
        const auto n = std::min (numSamples - offset, untilNextEvent());
        float* block[2] { io[0] + offset, numChannels > 1 ? io[1] + offset : nullptr };
        processChunk (block, numChannels, n, s);
        offset += n;
    }

    chainStatus.liveFactor.store (design::effectiveFactorIndex (s.oversampling.live, sampleRate), std::memory_order_relaxed);
    chainStatus.renderFactor.store (design::effectiveFactorIndex (s.oversampling.render, sampleRate), std::memory_order_relaxed);
    chainStatus.runningFactor.store (active->factorIndex(), std::memory_order_relaxed);
    chainStatus.enginesRun.store (enginesRun, std::memory_order_relaxed);
    chainStatus.filter.store (static_cast<int> (filter), std::memory_order_relaxed);
    chainStatus.latencySamples.store (latency, std::memory_order_relaxed);
    scope.setCeiling (ceilingGlide.current());
}

void GalenaChain::decide (const ChainSettings& s) noexcept
{
    // A new Filter changes the latency: fade out, switch while silent, warm up, fade in (as Halite).
    if (s.oversampling.filter != filter)
    {
        if (latencyLevel.atZero())
        {
            filter = s.oversampling.filter;
            latency = latencies[(size_t) filter];
            active = &engineFor (filter, requestedFactor (s));
            active->reset();
            outgoing = incoming = nullptr;
            engineFade.jumpTo (true);
            activeWarm = warmUps[(size_t) filter][(size_t) active->factorIndex()];
        }
        else
        {
            latencyLevel.moveTo (false);
        }
    }
    else if (activeWarm <= 0)
    {
        latencyLevel.moveTo (true);
    }

    selectEngine (s);

    // A mode switch waits for a running one to finish: dropping a half-faded curve would click.
    if (s.mode != mode && ! modeFade.moving())
    {
        previousMode = mode;
        mode = s.mode;
        modeFade.jumpTo (false);
        modeFade.moveTo (true);
        modeWeight = 0.0f;
        warmFade.moveTo (mode == Mode::warm);
    }

    // Delta's decimators start when it is asked for and run unheard until they carry their steady output.
    const auto wantDelta = s.delta || ! deltaFade.atZero();
    if (wantDelta && ! deltaRunning)
    {
        deltaWarm = warmUps[(size_t) filter][(size_t) active->factorIndex()];
        for (const auto* other : { outgoing, incoming })
            if (other != nullptr)
                deltaWarm = std::max (deltaWarm, warmUps[(size_t) filter][(size_t) other->factorIndex()]);
        deltaWarm = std::max (deltaWarm, 1);
    }
    deltaRunning = wantDelta;
    if (! s.delta)
    {
        deltaFade.moveTo (false);
    }
    else if (deltaWarm <= 0 && deltaFade.atZero())
    {
        // Warm's DC in L − y is about minus the main blocker's: start Delta's blocker there.
        for (size_t c = 0; c < 2; ++c)
            deltaBlocker[c].reset (-blocker[c].state());
        deltaFade.moveTo (true);
    }
    else if (deltaWarm <= 0)
    {
        deltaFade.moveTo (true);
    }
}

int GalenaChain::untilNextEvent() const noexcept
{
    // Every decision falls on the sample where its condition is met, whatever the host's blocks.
    auto limit = maxChunk;
    const auto consider = [&limit] (int samples) { if (samples > 0) limit = std::min (limit, samples); };
    if (incoming != nullptr)
        consider (incomingWarm);
    if (outgoing != nullptr)
        consider (engineFade.remaining());
    consider (activeWarm);
    consider (deltaWarm);
    consider (modeFade.remaining());
    consider (latencyLevel.remaining());
    consider (deltaFade.remaining());
    return limit;
}

void GalenaChain::processChunk (float* const* io, int numChannels, int n, const ChainSettings& s) noexcept
{
    constexpr auto history = (size_t) historyLength;

    for (size_t c = 0; c < (size_t) numChannels; ++c)
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            dry[c][history + i] = io[c][i];
            input[c][history + i] = sanitise (io[c][i]);
        }

    // c and g glide on their own, and c' is their quotient, so g · c' never passes the Ceiling during a move.
    ceilingGlide.setTarget (ceilingFor (s.ceilingDb));
    inputGlide.setTarget (gainFor (s.inputDb));
    for (size_t i = 0; i < (size_t) n; ++i)
    {
        const auto c = ceilingGlide.next(), g = inputGlide.next();
        ceilings[history + i] = c;
        inputGains[history + i] = g;
        clipCeilings[history + i] = quotientCeiling (c, g);
    }

    clip::CurveBlend curves;
    curves.to = mode;
    curves.from = previousMode;
    curves.fading = modeFade.moving();
    if (curves.fading)
    {
        modeWeights[0] = modeWeight;
        for (size_t i = 0; i < (size_t) n; ++i)
            modeWeights[i + 1] = modeFade.next();
        modeWeight = modeWeights[(size_t) n];
        curves.weights = modeWeights.data();
    }

    const auto run = [&] (Engine& e, std::array<std::vector<float>, 2>& out, std::array<std::vector<float>, 2>& d)
    {
        const auto& plan = e.plan();
        const float* in[2] { input[0].data() + history - (size_t) plan.padHost, input[1].data() + history - (size_t) plan.padHost };
        float* outs[2] { out[0].data(), out[1].data() };
        float* deltas[2] { d[0].data(), d[1].data() };
        e.process (in, numChannels, n, clipCeilings.data() + history - (size_t) plan.curveDelay, curves, outs,
                   deltaRunning ? deltas : nullptr, scratch);
    };

    run (*active, wet, delta);
    if (auto* other = outgoing != nullptr ? outgoing : incoming)
        run (*other, wetOther, deltaOther);

    if (outgoing != nullptr)
    {
        for (size_t i = 0; i < (size_t) n; ++i)
            engineWeights[i] = engineFade.next();
        for (size_t c = 0; c < (size_t) numChannels; ++c)
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                wet[c][i] = blend (wetOther[c][i], wet[c][i], engineWeights[i]);
                if (deltaRunning)
                    delta[c][i] = blend (deltaOther[c][i], delta[c][i], engineWeights[i]);
            }
    }

    // The safety clip and the gain after it (Delta's too) read the c' the audio was clipped with, and its c and g: T ago.
    const auto* clipCeiling = clipCeilings.data() + history - (size_t) latency;
    const auto* ceilingThen = ceilings.data() + history - (size_t) latency;
    const auto* inputThen = inputGains.data() + history - (size_t) latency;

    autoGainFade.moveTo (s.autoGain);
    outputGain.setTarget (gainFor (s.outputDb));
    bypassFade.moveTo (s.bypass);

    for (size_t i = 0; i < (size_t) n; ++i)
    {
        warmWeights[i] = warmFade.next();
        const auto inverse = 1.0f / ceilingThen[i];
        const auto autoGain = blend (inputThen[i], inverse, autoGainFade.next());
        const auto output = outputGain.next();
        gains[i] = isExactly (output, 1.0) ? autoGain : autoGain * output;
        deltaWeights[i] = deltaFade.next();
        bypassWeights[i] = bypassFade.next();
        levels[i] = latencyLevel.next();
    }

    for (size_t c = 0; c < (size_t) numChannels; ++c)
    {
        const auto* v = wet[c].data();
        auto* pre = before[c].data();
        auto* post = after[c].data();
        auto& hp = blocker[c];

        // The blocker runs in every mode, so it is settled when Warm fades it in.
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            const auto x = v[i];
            const auto high = (float) hp.process (x);
            pre[i] = blend (x, high, warmWeights[i]);
            // Not min/max: under DAZ they read a denormal as 0, and idle must pass it untouched.
            post[i] = std::abs (pre[i]) > clipCeiling[i] ? std::copysign (clipCeiling[i], pre[i]) : pre[i];
        }

        if (probe != nullptr)
            probe->safetyClip ((int) c, pre, post, clipCeiling, n);

        const auto* d = delta[c].data();
        const auto* dryAligned = dry[c].data() + history - (size_t) latency;
        auto& deltaHp = deltaBlocker[c];
        auto* out = io[c];

        for (size_t i = 0; i < (size_t) n; ++i)
        {
            const auto g = gains[i];
            auto y = isExactly (g, 1.0) ? post[i] : post[i] * g;

            if (deltaRunning)
            {
                const auto high = (float) deltaHp.process (d[i]);
                auto removed = blend (d[i], high, warmWeights[i]) + (pre[i] - post[i]);
                if (! isExactly (g, 1.0))
                    removed *= g;
                y = blend (y, removed, deltaWeights[i]);
            }

            auto o = blend (y, dryAligned[i], bypassWeights[i]);
            if (levels[i] < 1.0f)
                o *= levels[i];
            out[i] = o;
        }
    }

    const float* aligned[2] { input[0].data() + history - (size_t) latency, input[1].data() + history - (size_t) latency };
    const float* kept[2] { after[0].data(), after[1].data() };
    const float* sent[2] { io[0], numChannels > 1 ? io[1] : io[0] };
    scope.write (aligned, kept, sent, ceilingThen, inputThen, numChannels, n);

    shiftHistories (n);

    activeWarm = std::max (0, activeWarm - n);
    deltaWarm = std::max (0, deltaWarm - n);

    if (incoming != nullptr && (incomingWarm -= n) <= 0)
        promoteIncoming();
    else if (outgoing != nullptr && engineFade.atOne())
    {
        outgoing = nullptr;
    }
}

void GalenaChain::shiftHistories (int n) noexcept
{
    const auto from = (size_t) n, length = (size_t) historyLength;
    for (size_t c = 0; c < 2; ++c)
    {
        std::copy (input[c].begin() + (std::ptrdiff_t) from, input[c].begin() + (std::ptrdiff_t) (from + length), input[c].begin());
        std::copy (dry[c].begin() + (std::ptrdiff_t) from, dry[c].begin() + (std::ptrdiff_t) (from + length), dry[c].begin());
    }
    for (auto* v : { &ceilings, &inputGains, &clipCeilings })
        std::copy (v->begin() + (std::ptrdiff_t) from, v->begin() + (std::ptrdiff_t) (from + length), v->begin());
}

} // namespace galena::dsp
