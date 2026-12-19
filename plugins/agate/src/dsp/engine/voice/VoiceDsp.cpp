#include "dsp/engine/voice/VoiceDsp.h"

#include "dsp/engine/voice/Pair.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace agate::voice
{

using engine::ModSource;
using engine::ModTarget;

namespace
{
    const engine::VoiceSettings defaultSettings {};

    // The field ranges of delay, attack, hold, decay and release (../NOTES.md, Envelopes).
    constexpr std::array<double, 5> envelopeMaxima { 10.0, 20.0, 10.0, 20.0, 20.0 };

    /** clamp (base, range)·2^m, clamped again; the multiply is skipped when the matrix adds nothing. */
    double scaledTime (float base, float octaves, double maximum) noexcept
    {
        auto t = (double) base;
        if (! juce::exactlyEqual (octaves, 0.0f))
            t *= std::exp2 ((double) octaves);
        return std::clamp (t, 0.0, maximum);
    }

    ModSource lfoSource (int i) noexcept { return (ModSource) ((int) ModSource::lfo1 + i); }
    ModSource envelopeSource (int i) noexcept { return (ModSource) ((int) ModSource::env1 + i); }
    ModTarget cutoffTarget (int f) noexcept { return f == 0 ? ModTarget::filter1Cutoff : ModTarget::filter2Cutoff; }
    ModTarget resonanceTarget (int f) noexcept { return f == 0 ? ModTarget::filter1Resonance : ModTarget::filter2Resonance; }

    int samplesFor (double seconds, double rate) noexcept { return std::max (1, (int) std::lround (seconds * rate)); }

    constexpr int historyTick = 16;

    void emit (float* out, const float* x, int n, bool replace) noexcept
    {
        if (replace)
            std::copy (x, x + n, out);
        else
            for (int i = 0; i < n; ++i)
                out[i] += x[i];
    }

    // A zero gain writes +0.0 or adds nothing, as an ended voice does, so where the voice ends
    // inside a segment never shows in the sign of a zero (Gate 7).
    void emitScaled (float* out, const float* x, float g, int n, bool replace) noexcept
    {
        // A unit gain is a copy, never a multiply: x·1.0f flushes a denormal under DAZ (Gate 1).
        if (juce::exactlyEqual (g, 1.0f))
            emit (out, x, n, replace);
        else if (juce::exactlyEqual (g, 0.0f))
        {
            if (replace)
                std::fill (out, out + n, 0.0f);
        }
        else if (replace)
            for (int i = 0; i < n; ++i)
                out[i] = x[i] * g;
        else
            for (int i = 0; i < n; ++i)
                out[i] += x[i] * g;
    }

    // A unit gain passes the sample through unmultiplied here too: the first chunk of a neutral voice
    // runs this path while ENV 1 arrives at its sustain.
    // The selects as masks, four samples at a time: a branch per sample cost more than the multiply.
    void emitGains (float* out, const float* x, const float* g, int n, bool replace) noexcept
    {
        int i = 0;

       #if AGATE_PAIR_SSE2
        const auto one = _mm_set1_ps (1.0f), zero = _mm_setzero_ps();

        for (; i + 4 <= n; i += 4)
        {
            const auto xs = _mm_loadu_ps (x + i), gs = _mm_loadu_ps (g + i);
            const auto unit = _mm_cmpeq_ps (gs, one), silent = _mm_cmpeq_ps (gs, zero);
            const auto scaled = _mm_or_ps (_mm_and_ps (unit, xs), _mm_andnot_ps (unit, _mm_mul_ps (xs, gs)));

            if (replace)
            {
                _mm_storeu_ps (out + i, _mm_andnot_ps (silent, scaled));
            }
            else
            {
                const auto o = _mm_loadu_ps (out + i);
                _mm_storeu_ps (out + i, _mm_or_ps (_mm_and_ps (silent, o), _mm_andnot_ps (silent, _mm_add_ps (o, scaled))));
            }
        }
       #elif AGATE_PAIR_NEON
        const auto one = vdupq_n_f32 (1.0f), zero = vdupq_n_f32 (0.0f);

        for (; i + 4 <= n; i += 4)
        {
            const auto xs = vld1q_f32 (x + i), gs = vld1q_f32 (g + i);
            const auto unit = vceqq_f32 (gs, one), silent = vceqq_f32 (gs, zero);
            const auto scaled = vbslq_f32 (unit, xs, vmulq_f32 (xs, gs));

            if (replace)
            {
                vst1q_f32 (out + i, vbslq_f32 (silent, zero, scaled));
            }
            else
            {
                const auto o = vld1q_f32 (out + i);
                vst1q_f32 (out + i, vbslq_f32 (silent, o, vaddq_f32 (o, scaled)));
            }
        }
       #endif

        for (; i < n; ++i)
        {
            if (replace)
                out[i] = juce::exactlyEqual (g[i], 1.0f) ? x[i] : (juce::exactlyEqual (g[i], 0.0f) ? 0.0f : x[i] * g[i]);
            else
                out[i] = juce::exactlyEqual (g[i], 1.0f) ? out[i] + x[i] : (juce::exactlyEqual (g[i], 0.0f) ? out[i] : out[i] + x[i] * g[i]);
        }
    }
} // namespace

std::uint32_t lfoSeed (std::uint32_t voiceSeed, int lfo) noexcept
{
    // One xorshift step over a golden-ratio offset per LFO, so the four never share a sequence.
    auto x = voiceSeed ^ (0x9E3779B9u * (std::uint32_t) (lfo + 1));
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x != 0 ? x : 1u;
}

//==============================================================================
void ControlInputs::set (const VoiceControl& c, const engine::TargetSums& sums) noexcept
{
    using engine::ModTarget;

    // The control's floats lie in one run before the tempo; the voice's targets in three runs:
    // filter cutoff … blend, the LFO rates, the envelope times and sustains.
    static_assert (sizeof (EnvelopeControl) == 6 * sizeof (float));
    static_assert (offsetof (VoiceControl, tempoBpm) == 24 * sizeof (float));
    static_assert ((int) ModTarget::blend - (int) ModTarget::filter1Cutoff == 5);
    static_assert ((int) ModTarget::lfo4Rate - (int) ModTarget::lfo1Rate == 3);
    static_assert ((int) ModTarget::env3Sustain - (int) ModTarget::env1Delay == 17);

    auto* v = values.data();
    std::memcpy (v, &c, 24 * sizeof (float));

    const auto* s = sums.values.data();
    std::memcpy (v + 24, s + (int) ModTarget::filter1Cutoff, 6 * sizeof (float));
    std::memcpy (v + 30, s + (int) ModTarget::lfo1Rate, 4 * sizeof (float));
    std::memcpy (v + 34, s + (int) ModTarget::env1Delay, 18 * sizeof (float));
    tempo = c.tempoBpm;
}

bool ControlInputs::matches (const VoiceControl& c, const engine::TargetSums& sums) const noexcept
{
    using engine::ModTarget;

    const auto* v = values.data();
    const auto* s = sums.values.data();
    return std::memcmp (v, &c, 24 * sizeof (float)) == 0
        && std::memcmp (v + 24, s + (int) ModTarget::filter1Cutoff, 6 * sizeof (float)) == 0
        && std::memcmp (v + 30, s + (int) ModTarget::lfo1Rate, 4 * sizeof (float)) == 0
        && std::memcmp (v + 34, s + (int) ModTarget::env1Delay, 18 * sizeof (float)) == 0
        && std::memcmp (&tempo, &c.tempoBpm, sizeof (tempo)) == 0;
}

bool ControlInputs::operator== (const ControlInputs& other) const noexcept
{
    // Bitwise, so a −0 for a +0 counts as a change: never a false match.
    return std::memcmp (values.data(), other.values.data(), sizeof (values)) == 0 && std::memcmp (&tempo, &other.tempo, sizeof (tempo)) == 0;
}

//==============================================================================
void SamplerVoice::prepare (double sampleRate, int maxBlockSize)
{
    // render() works in fixed chunks, so nothing here depends on the block size.
    juce::ignoreUnused (maxBlockSize);

    rate = sampleRate;
    env1Smoother.setCoefficient (onePoleCoefficient (env1SmootherTime, rate));
    gainLeft.setCoefficient (onePoleCoefficient (gainSmootherTime, rate));
    gainRight.setCoefficient (onePoleCoefficient (gainSmootherTime, rate));
    driveSmoother.setCoefficient (onePoleCoefficient (gainSmootherTime, rate));
    blendSmoother.setCoefficient (onePoleCoefficient (gainSmootherTime, rate));
    cutoffLow = hzToSemitones (minimumCutoffHz);
    cutoffHigh = hzToSemitones (std::min (maximumCutoffHz, maximumCutoffRatio * rate));
}

Envelope::Times SamplerVoice::envelopeTimes (int e, const EnvelopeControl& c, const engine::TargetSums& sums) const noexcept
{
    const auto stage = [&] (float base, int index)
    {
        return scaledTime (base, sums[engine::envTimeTarget (e, index)], envelopeMaxima[(size_t) index]);
    };

    auto decay = stage (c.decay, 3);
    auto release = stage (c.release, 4);

    if (e == 0)
    {
        decay = std::max (decay, env1Floor);
        release = std::max (release, env1Floor);
    }

    return { stage (c.delay, 0) * rate, stage (c.attack, 1) * rate, stage (c.hold, 2) * rate, decay * rate, release * rate };
}

Envelope::Curves SamplerVoice::envelopeCurves (int e) const noexcept
{
    const auto& s = settings->env[(size_t) e];
    return { (double) s.attackCurve, (double) s.decayCurve, (double) s.releaseCurve };
}

void SamplerVoice::start (const VoiceStart& s) noexcept
{
    settings = s.settings != nullptr ? s.settings : &defaultSettings;
    groupIndex = s.groupIndex;
    channels = std::clamp (s.inputChannels, 1, maxChannels);
    ampVelocityGain = s.ampVelocityGain;

    for (int e = 1; e < engine::numEnvelopes; ++e)
    {
        const auto sensitivity = std::clamp ((double) settings->env[(size_t) e].velocity, 0.0, 1.0);
        modEnvelopeScale[(size_t) e - 1] = 1.0 - sensitivity * (1.0 - std::clamp ((double) s.velocity, 0.0, 1.0));
    }

    over = killing = false;
    kill.clear();
    killLevel = 1.0;
    firstTick = true;
    pendingLfo = pendingEnvelopes = 0;
    age = 0;

    bank.configure (*settings);
    bank.reset();
    bankFade.clear();
    drive.reset();
    driveOn = false;
    driveFade.clear();
    driveTarget = 0.0;
    driveSmoother.jump (0.0);
    historyPosition = historyFill = 0;

    engine::TargetSums none;

    if (const auto* other = dynamic_cast<const SamplerVoice*> (s.handOver); other != nullptr && other != this)
    {
        // Legato hand-over: envelopes and LFOs go on where the old voice was (no re-attack, no
        // vibrato restart); the old voice's pending samples are caught up first.
        envelopes = other->envelopes;
        for (int e = 1; e < engine::numEnvelopes; ++e)
            envelopes[(size_t) e].advance (other->pendingEnvelopes);
        env1Smoother = other->env1Smoother;

        lfos = other->lfos;
        lfoIncrement = other->lfoIncrement;
        lfoDepth = other->lfoDepth;
        lfoValues = other->lfoValues;
        for (int i = 0; i < engine::numLfos; ++i)
            lfos[(size_t) i].advance (lfoIncrement[(size_t) i] * other->pendingLfo);
        age = other->age + other->pendingLfo;
    }
    else
    {
        for (int e = 0; e < engine::numEnvelopes; ++e)
            envelopes[(size_t) e].start (0.0, envelopeTimes (e, s.control.envelopes[(size_t) e], none),
                                         s.control.envelopes[(size_t) e].sustain, envelopeCurves (e));
        env1Smoother.reset (0.0);

        // The voice's draw sets the random phases in LFO order; each LFO's random values come from its own seed.
        myzel::dsp::Rng draw (s.seed);
        for (int i = 0; i < engine::numLfos; ++i)
        {
            const auto& l = settings->lfo[(size_t) i];
            const auto phase = l.randomPhase ? (double) draw.uniform() : (double) l.phase;
            myzel::dsp::Rng own (lfoSeed (s.seed, i));
            lfos[(size_t) i].start (phase, own);
            lfoDepth[(size_t) i] = 1.0;
            lfoValues[(size_t) i] = 0.0;
        }
    }

    gainLeft.reset (1.0);
    gainRight.reset (1.0);
    startRamp.clear();
    if (s.startRampSamples > 0)
        startRamp.start (s.startRampSamples);

    controlStale = true;
    applyControl (s.control, none, true);
    env1AtTick = (float) (envelopes[0].get() * ampVelocityGain);
}

void SamplerVoice::tick (const VoiceControl& control, const engine::ModSources& sources, const CompiledMatrix& matrix,
                         engine::TargetSums& sums) noexcept
{
    // ENV 2, 3 and the LFOs are only read here, so they advance here, by what was rendered since.
    for (int e = 1; e < engine::numEnvelopes; ++e)
        envelopes[(size_t) e].advance (pendingEnvelopes);
    pendingEnvelopes = 0;

    for (int i = 0; i < engine::numLfos; ++i)
        lfos[(size_t) i].advance (lfoIncrement[(size_t) i] * pendingLfo);
    age += pendingLfo;
    pendingLfo = 0;

    SourceValues values;
    fillEngineSources (values, sources);
    values.fixed[(size_t) ModSource::env1] = (float) (envelopes[0].get() * ampVelocityGain);
    for (int e = 1; e < engine::numEnvelopes; ++e)
        values.fixed[(size_t) envelopeSource (e)] = (float) (envelopes[(size_t) e].get() * modEnvelopeScale[(size_t) e - 1]);

    std::array<double, engine::numLfos> raw {};

    for (int i = 0; i < engine::numLfos; ++i)
    {
        const auto& l = settings->lfo[(size_t) i];

        if (! l.poly)
        {
            lfoValues[(size_t) i] = sources.instrument != nullptr ? sources.instrument->monoLfo[(size_t) i] : 0.0f;
            values.fixed[(size_t) lfoSource (i)] = (float) lfoValues[(size_t) i];
        }
        else if (matrix.reads (lfoSource (i)))
        {
            raw[(size_t) i] = lfos[(size_t) i].value (l.shape) * lfoFadeGain (l, (double) age / rate);
            values.fixed[(size_t) lfoSource (i)] = (float) (raw[(size_t) i] * lfoDepth[(size_t) i]);
        }
    }

    // Depth slots first, so this tick's LFO values carry this tick's depth; an LFO modulating an
    // LFO's depth reads it one tick late.
    sums.clear();
    matrix.accumulate (matrix.depthSlots, values, groupIndex, sums);

    for (int i = 0; i < engine::numLfos; ++i)
    {
        if (! settings->lfo[(size_t) i].poly)
            continue;

        lfoDepth[(size_t) i] = std::clamp (1.0 + (double) sums[engine::lfoDepthTarget (i)], 0.0, 2.0);
        lfoValues[(size_t) i] = raw[(size_t) i] * lfoDepth[(size_t) i];
        values.fixed[(size_t) lfoSource (i)] = (float) lfoValues[(size_t) i];
    }

    matrix.accumulate (matrix.tickSlots, values, groupIndex, sums);

    applyControl (control, sums, firstTick);
    firstTick = false;
    env1AtTick = (float) (envelopes[0].get() * ampVelocityGain);
}

void SamplerVoice::applyControl (const VoiceControl& control, const engine::TargetSums& sums, bool immediately) noexcept
{
    const auto stale = controlStale || immediately;
    controlStale = false;

    // With the inputs of the last call every step below would leave its state as it is.
    if (! stale && controlInputs.matches (control, sums))
        return;

    controlInputs.set (control, sums);

    for (int f = 0; f < engine::numFilters; ++f)
    {
        const auto st = std::clamp ((double) control.cutoffSt[(size_t) f] + sums[cutoffTarget (f)], cutoffLow, cutoffHigh);
        const auto r = std::clamp ((double) control.resonance[(size_t) f] + sums[resonanceTarget (f)], 0.0, 1.0);
        const auto changed = stale || ! juce::exactlyEqual (st, cutoffSt[(size_t) f]) || ! juce::exactlyEqual (r, resonance[(size_t) f]);
        cutoffSt[(size_t) f] = st;
        resonance[(size_t) f] = r;

        const auto toBank = bank.slot (f).active();
        const auto toOutgoing = bankFade.running() && outgoing.slot (f).active();

        if (changed && (toBank || toOutgoing))
        {
            const auto hz = semitonesToHz (cutoffSt[(size_t) f]);
            if (toBank)
                bank.setControl (f, hz, resonance[(size_t) f], rate);
            if (toOutgoing)
                outgoing.setControl (f, hz, resonance[(size_t) f], rate);
        }
    }

    const auto b = std::clamp ((double) control.blend + sums[ModTarget::blend], 0.0, 1.0);
    if (immediately)
        blendSmoother.jump (b);
    else
        blendSmoother.setTarget (b);

    const auto u = std::clamp ((double) control.drive + sums[ModTarget::drive], 0.0, 1.0);

    if (u > 0.0)
    {
        const auto d = driveFactor (u);

        if (! driveOn)
        {
            driveOn = true;
            driveTarget = d;
            driveSmoother.jump (d);

            if (immediately)
            {
                drive.reset();
                driveFade.clear();
            }
            else if (driveFade.running())
            {
                driveFade.reverse();
            }
            else
            {
                warmDrive (d);
                driveFade.start (samplesFor (driveChangeTime, rate));
            }

            driveFadingIn = true;
        }
        else
        {
            driveTarget = d;

            if (immediately)
                driveSmoother.jump (d);
            else
                driveSmoother.setTarget (d);
        }
    }
    else if (driveOn)
    {
        // The driven path fades out at the drive it had reached.
        driveOn = false;
        driveTarget = driveSmoother.get();
        driveSmoother.jump (driveTarget);

        if (immediately)
            driveFade.clear();
        else if (driveFade.running())
            driveFade.reverse();
        else
            driveFade.start (samplesFor (driveChangeTime, rate));

        driveFadingIn = false;
    }

    std::array<float, engine::numLfos> rates;
    for (int i = 0; i < engine::numLfos; ++i)
        rates[(size_t) i] = sums[engine::lfoRateTarget (i)];

    if (stale || ! juce::exactlyEqual (control.tempoBpm, lfoTempo) || std::memcmp (rates.data(), lfoRateInputs.data(), sizeof (rates)) != 0)
    {
        lfoTempo = control.tempoBpm;
        lfoRateInputs = rates;

        for (int i = 0; i < engine::numLfos; ++i)
            lfoIncrement[(size_t) i] = lfoRateHz (settings->lfo[(size_t) i], control.tempoBpm, rates[(size_t) i]) / rate;
    }

    for (int e = 0; e < engine::numEnvelopes; ++e)
    {
        auto& env = envelopes[(size_t) e];
        const auto& c = control.envelopes[(size_t) e];

        // The control's six fields, then the matrix's five times and its sustain, compared where they lie.
        static_assert (sizeof (EnvelopeControl) == 6 * sizeof (float));
        auto& own = envelopeInputs[(size_t) e];
        const auto* times = &sums.values[(size_t) engine::envTimeTarget (e, 0)];
        const auto& sustainSum = sums.values[(size_t) engine::envSustainTarget (e)];

        if (! stale && std::memcmp (own.data(), &c, 6 * sizeof (float)) == 0 && std::memcmp (own.data() + 6, times, 5 * sizeof (float)) == 0
            && std::memcmp (own.data() + 11, &sustainSum, sizeof (float)) == 0)
            continue;

        std::memcpy (own.data(), &c, 6 * sizeof (float));
        std::memcpy (own.data() + 6, times, 5 * sizeof (float));
        own[11] = sustainSum;
        env.setTimes (envelopeTimes (e, c, sums));
        env.setCurves (envelopeCurves (e));
        env.setSustain ((double) c.sustain + sums[engine::envSustainTarget (e)], immediately);
    }
}

void SamplerVoice::setGains (float left, float right) noexcept
{
    gainLeft.setTarget (left);
    gainRight.setTarget (right);
}

void SamplerVoice::render (const float* const* input, float* left, float* right, int numSamples, bool replace) noexcept
{
    for (int done = 0; done < numSamples;)
    {
        const auto n = std::min (chunkSize, numSamples - done);
        const float* in[maxChannels] = { input[0] + done, input[channels > 1 ? 1 : 0] + done };
        renderChunk (in, left + done, right + done, n, replace);
        done += n;
    }
}

void SamplerVoice::renderChunk (const float* const* input, float* left, float* right, int n, bool replace) noexcept
{
    if (over)
    {
        if (replace)
        {
            std::fill (left, left + n, 0.0f);
            std::fill (right, right + n, 0.0f);
        }
        return;
    }

    pendingLfo += n;
    pendingEnvelopes += n;

    const float* source[maxChannels] = { input[0], input[1] };

    // Always, so the warm-up never depends on where a segment ended (Gate 7).
    remember (input, n);

    if (driveOn || driveFade.running() || bank.active() || bankFade.running())
    {
        shape (input, n);
        source[0] = shaped[0].data();
        source[1] = shaped[1].data();
    }

    writeOutput (source, left, right, n, replace);
}

void SamplerVoice::shape (const float* const* input, int n) noexcept
{
    using Block = std::array<double, chunkSize>;
    std::array<double, chunkSize> blends, drives, driveMix, bankMix;
    std::array<Block, maxChannels> x, aside, scratch;

    const auto driving = driveOn || driveFade.running();
    const auto driveFading = driveFade.running();
    const auto filtering = bank.active() || bankFade.running();
    const auto bankFading = bankFade.running();
    const auto stereo = channels > 1;

    // The control ramps once per sample, shared by both channels; a settled smoother's next() is its value.
    if (blendSmoother.settled())
        std::fill (blends.begin(), blends.begin() + n, blendSmoother.get());
    else
        for (int i = 0; i < n; ++i)
            blends[(size_t) i] = blendSmoother.next();

    // Undriven, with no bank crossfade: the filters read the source and write shaped themselves, the
    // same conversions without the two copies.
    if (! driving && ! bankFading && filtering
        && bank.processFloat (input[0], stereo ? input[1] : nullptr, shaped[0].data(), shaped[1].data(), n, blends.data()))
        return;

    for (int i = 0; i < n; ++i)
    {
        if (driving)
            drives[(size_t) i] = driveSmoother.next();

        if (driveFading)
        {
            const auto w = driveFade.next();
            driveMix[(size_t) i] = driveFadingIn ? w : 1.0 - w;
        }

        if (bankFading)
            bankMix[(size_t) i] = bankFade.next();
    }

    for (int c = 0; c < channels; ++c)
    {
        auto& v = x[(size_t) c];
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = (double) input[c][i];

        if (! driving)
            continue;

        if (driveFading)
        {
            auto& dry = aside[(size_t) c];
            std::copy (v.begin(), v.begin() + n, dry.begin());
            drive.process (v.data(), n, c, drives.data());
            for (size_t i = 0; i < (size_t) n; ++i)
                v[i] = (1.0 - driveMix[i]) * dry[i] + driveMix[i] * v[i];
        }
        else
        {
            drive.process (v.data(), n, c, drives.data());
        }
    }

    if (filtering)
    {
        auto* right = stereo ? x[1].data() : nullptr;

        if (bankFading)
        {
            for (int c = 0; c < channels; ++c)
                std::copy (x[(size_t) c].begin(), x[(size_t) c].begin() + n, aside[(size_t) c].begin());

            outgoing.process (aside[0].data(), stereo ? aside[1].data() : nullptr, n, blends.data(), scratch[0].data(), scratch[1].data());
            bank.process (x[0].data(), right, n, blends.data(), scratch[0].data(), scratch[1].data());

            for (int c = 0; c < channels; ++c)
                for (size_t i = 0; i < (size_t) n; ++i)
                    x[(size_t) c][i] = (1.0 - bankMix[i]) * aside[(size_t) c][i] + bankMix[i] * x[(size_t) c][i];
        }
        else
        {
            bank.process (x[0].data(), right, n, blends.data(), scratch[0].data(), scratch[1].data());
        }
    }

    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            shaped[(size_t) c][(size_t) i] = (float) x[(size_t) c][(size_t) i];
}

void SamplerVoice::remember (const float* const* input, int n) noexcept
{
    for (int done = 0; done < n;)
    {
        const auto m = std::min (n - done, driveWarmupSamples - historyPosition);

        // A whole tick is the usual piece: a copy of constant size the compiler writes out inline.
        for (int c = 0; c < channels; ++c)
            if (m == historyTick)
                std::memcpy (history[(size_t) c].data() + historyPosition, input[c] + done, historyTick * sizeof (float));
            else
                std::copy (input[c] + done, input[c] + done + m, history[(size_t) c].begin() + historyPosition);

        historyPosition = (historyPosition + m) % driveWarmupSamples;
        done += m;
    }

    historyFill = std::min (historyFill + n, driveWarmupSamples);
}

void SamplerVoice::warmDrive (double d) noexcept
{
    drive.reset();

    // Oldest first: the ring's tail, then its head.
    const auto first = historyFill < driveWarmupSamples ? 0 : historyPosition;
    const auto tail = historyFill < driveWarmupSamples ? historyFill : driveWarmupSamples - historyPosition;

    for (int c = 0; c < channels; ++c)
    {
        const auto& h = history[(size_t) c];
        drive.warm (h.data() + first, tail, c, d);
        drive.warm (h.data(), historyFill - tail, c, d);
    }
}

bool SamplerVoice::gainsStationary() const noexcept
{
    return ! startRamp.running() && ! killing && envelopes[0].stationary() && env1Smoother.isPrimed() && env1Smoother.settled()
           && juce::exactlyEqual (env1Smoother.get(), envelopes[0].get()) && gainLeft.settled() && gainRight.settled();
}

double SamplerVoice::killGain() noexcept
{
    killLevel = killFrom * (1.0 - kill.next());
    return killLevel;
}

void SamplerVoice::writeOutput (const float* const* source, float* left, float* right, int n, bool replace) noexcept
{
    const auto* l = source[0];
    const auto* r = channels > 1 ? source[1] : source[0];

    if (gainsStationary())
    {
        const auto level = env1Smoother.get();
        emitScaled (left, l, (float) (level * gainLeft.get()), n, replace);
        emitScaled (right, r, (float) (level * gainRight.get()), n, replace);

        if (envelopes[0].finished())
            over = true;
        return;
    }

    std::array<double, chunkSize> level;
    std::array<float, chunkSize> gl, gr;
    auto& env = envelopes[0];

    for (size_t i = 0; i < (size_t) n; ++i)
    {
        env1Smoother.setTarget (env.next());
        auto v = env1Smoother.next();

        if (env.finished() && v < env1EndLevel)
        {
            env1Smoother.jump (0.0);
            v = 0.0;
        }

        level[i] = v;
    }

    if (startRamp.running())
        for (size_t i = 0; i < (size_t) n; ++i)
            level[i] *= startRamp.next();

    if (killing)
        for (size_t i = 0; i < (size_t) n; ++i)
            level[i] *= killGain();

    if (gainLeft.settled() && gainRight.settled())
    {
        const auto a = gainLeft.get(), b = gainRight.get();
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            gl[i] = (float) (level[i] * a);
            gr[i] = (float) (level[i] * b);
        }
    }
    else
    {
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            gl[i] = (float) (level[i] * gainLeft.next());
            gr[i] = (float) (level[i] * gainRight.next());
        }
    }

    emitGains (left, l, gl.data(), n, replace);
    emitGains (right, r, gr.data(), n, replace);

    if ((killing && ! kill.running()) || (envelopes[0].finished() && env1Smoother.get() <= 0.0))
        over = true;
}

void SamplerVoice::release() noexcept
{
    if (over)
        return;

    for (int e = 1; e < engine::numEnvelopes; ++e)
        envelopes[(size_t) e].advance (pendingEnvelopes);
    pendingEnvelopes = 0;

    for (auto& e : envelopes)
        e.release();
}

void SamplerVoice::fadeOut (int numSamples) noexcept
{
    if (over)
        return;

    // A second fade only ever shortens the first, from the gain it has reached.
    if (killing && numSamples >= kill.remaining())
        return;

    killFrom = killing ? killLevel : 1.0;
    kill.start (std::max (numSamples, 1));
    killing = true;
}

void SamplerVoice::remap (const engine::VoiceSettings& s, int index) noexcept
{
    settings = &s;
    groupIndex = index;
    controlStale = true;

    auto next = bank;

    if (next.configure (s))
    {
        // The new structure takes the last tick's control at once, so the crossfade starts from real coefficients.
        for (int f = 0; f < engine::numFilters; ++f)
            if (next.slot (f).active())
                next.setControl (f, semitonesToHz (cutoffSt[(size_t) f]), resonance[(size_t) f], rate);

        if (! over)
        {
            outgoing = bank;
            bankFade.start (samplesFor (filterChangeTime, rate));
        }

        bank = next;
    }
}

//==============================================================================
void MonoLfos::tick (std::int64_t t, const engine::VoiceSettings& settings, const CompiledMatrix& matrix,
                     const TempoAnchor& anchor, bool firstNote, engine::InstrumentSources& sources) noexcept
{
    if (! seeded)
    {
        for (int i = 0; i < engine::numLfos; ++i)
        {
            myzel::dsp::Rng own (lfoSeed (settings.seed, i));
            lfos[(size_t) i].start ((double) settings.lfo[(size_t) i].phase, own);
            increment[(size_t) i] = 0.0;
        }

        seeded = true;
        lastTick = fadeStart = t;
        sources.monoLfo.fill (0.0f);
    }

    if (firstNote)
        fadeStart = t;

    const auto elapsed = (double) (t - lastTick);
    lastTick = t;

    // Global sources only; another mono LFO is read at its value from the last tick.
    SourceValues values;
    fillEngineSources (values, { &sources, nullptr });
    for (int i = 0; i < engine::numLfos; ++i)
        values.fixed[(size_t) lfoSource (i)] = sources.monoLfo[(size_t) i];

    engine::TargetSums sums;
    matrix.accumulate (matrix.monoLfoSlots, values, -1, sums);

    for (int i = 0; i < engine::numLfos; ++i)
    {
        const auto& l = settings.lfo[(size_t) i];
        auto& lfo = lfos[(size_t) i];

        if (l.poly)
        {
            sources.monoLfo[(size_t) i] = 0.0f;
            continue;
        }

        if (l.sync)
        {
            // Locked to the song position: φ = phase + beats/(beats per cycle); the rate target does not apply.
            const auto beats = anchor.beats + (double) (t - anchor.sample) * anchor.bpm / 60.0 / rate;
            lfo.setCycles ((double) l.phase + beats / l.syncRate.beats());
        }
        else
        {
            lfo.advance (increment[(size_t) i] * elapsed);
            increment[(size_t) i] = lfoRateHz (l, anchor.bpm, sums[engine::lfoRateTarget (i)]) / rate;
        }

        const auto depth = std::clamp (1.0 + (double) sums[engine::lfoDepthTarget (i)], 0.0, 2.0);
        const auto fade = lfoFadeGain (l, (double) (t - fadeStart) / rate);
        sources.monoLfo[(size_t) i] = (float) (lfo.value (l.shape) * fade * depth);
    }
}

//==============================================================================
void VoiceDspFactory::prepare (double sampleRate, int maxBlockSize)
{
    rate = sampleRate;
    blockSize = maxBlockSize;
}

std::unique_ptr<VoiceProcessor> VoiceDspFactory::createVoice()
{
    auto v = std::make_unique<SamplerVoice>();
    if (rate > 0.0)
        v->prepare (rate, blockSize);
    return v;
}

std::unique_ptr<InstrumentModulation> VoiceDspFactory::createInstrumentModulation()
{
    auto m = std::make_unique<MonoLfos>();
    if (rate > 0.0)
        m->prepare (rate);
    return m;
}

std::shared_ptr<const CompiledMatrix> VoiceDspFactory::compileMatrix (const engine::Instrument& instrument,
                                                                      std::span<const juce::String> groupIds) const
{
    return CompiledMatrix::compile (instrument, groupIds);
}

void VoiceDspFactory::evaluateNoteOn (const CompiledMatrix& matrix, const engine::ModSources& sources,
                                      const engine::VoiceSettings& settings, int groupIndex,
                                      engine::TargetSums& sums) const noexcept
{
    // Envelopes at their start level (0); poly LFOs at their start phase, before any fade-in. The
    // random shapes and a random phase are the voice's draw, which does not exist yet: they read 0
    // and the set phase.
    SourceValues values;
    fillEngineSources (values, sources);

    std::array<double, engine::numLfos> raw {};

    for (int i = 0; i < engine::numLfos; ++i)
    {
        const auto& l = settings.lfo[(size_t) i];

        if (! l.poly)
        {
            values.fixed[(size_t) lfoSource (i)] = sources.instrument != nullptr ? sources.instrument->monoLfo[(size_t) i] : 0.0f;
            continue;
        }

        raw[(size_t) i] = lfoShape (l.shape, (double) l.phase, 0.0, 0.0) * lfoFadeGain (l, 0.0);
        values.fixed[(size_t) lfoSource (i)] = (float) raw[(size_t) i];
    }

    engine::TargetSums depth;
    matrix.accumulate (matrix.depthSlots, values, groupIndex, depth);

    for (int i = 0; i < engine::numLfos; ++i)
        if (settings.lfo[(size_t) i].poly)
            values.fixed[(size_t) lfoSource (i)] = (float) (raw[(size_t) i] * std::clamp (1.0 + (double) depth[engine::lfoDepthTarget (i)], 0.0, 2.0));

    sums.clear();
    matrix.accumulate (matrix.noteOnSlots, values, groupIndex, sums);
}

std::unique_ptr<VoiceFactory> makeVoiceFactory()
{
    return std::make_unique<VoiceDspFactory>();
}

} // namespace agate::voice
