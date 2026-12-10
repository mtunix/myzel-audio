#include "dsp/switching/SwitchEngine.h"

#include "dsp/link/Segment.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace calcite::switching
{

namespace
{
    float dbToGain (float db) noexcept
    {
        return juce::exactlyEqual (db, 0.0f) ? 1.0f : std::pow (10.0f, db / 20.0f);
    }

    /** 0 … 1 along a raised cosine: no corner at either end, so a fade adds no click of its own. */
    float smooth (float u) noexcept
    {
        return 0.5f - 0.5f * std::cos (std::numbers::pi_v<float> * u);
    }

    /** Moves value one step towards target, landing on it exactly. */
    float stepTowards (float value, float target, float step) noexcept
    {
        return value < target ? std::min (target, value + step) : std::max (target, value - step);
    }
}

void SwitchEngine::prepare (double sampleRate, int maximumBlockSize, int, int maximumDelay)
{
    rate = sampleRate;
    maxBlock = std::max (1, maximumBlockSize);
    refLeft.assign ((size_t) maxBlock, 0.0f);
    refRight.assign ((size_t) maxBlock, 0.0f);
    for (auto& line : delayLine)
        line.assign ((size_t) std::max (0, maximumDelay) + 1, 0.0f);
    // Any track starts by reading the delay's worth before the play position, which no Tap wrote.
    behindThreshold = std::max ((int) std::lround (behindSeconds * sampleRate), 2 * std::max (0, maximumDelay));
    mixMeter.prepare (sampleRate, matchWindowSeconds);
    refMeter.prepare (sampleRate, matchWindowSeconds);
    crossfadeStep = static_cast<float> (1.0 / (crossfadeSeconds * sampleRate));
    sourceStep = static_cast<float> (1.0 / (sourceFadeSeconds * sampleRate));
    reset();
}

void SwitchEngine::reset()
{
    mixMeter.reset();
    refMeter.reset();
    playing = endpoint.chosenLinkId();
    sourceFade = 1.0f;
    crossfade = 0.0f;
    matchDb.reset();
    blockStartMatchDb = 0.0f;
    matchWeight = 1.0f;
    trimGain = trimStart = trimTarget = 1.0f;
    trimRampLeft = trimRampLength = 0;
    for (auto& line : delayLine)
        std::fill (line.begin(), line.end(), 0.0f);
    behindSamples = 0;
    delayWrite = 0;
    delay = -1;
    delayGain = 1.0f;
}

void SwitchEngine::delayMix (float* const* channels, int numChannels, int n) noexcept
{
    const auto length = (int) delayLine[0].size();
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* line = delayLine[ch].data();
        auto w = delayWrite;
        for (int i = 0; i < n; ++i)
        {
            const auto x = channels[ch][i];
            line[w] = x;
            if (delay > 0)
                channels[ch][i] = line[w >= delay ? w - delay : w - delay + length];
            if (++w == length)
                w = 0;
        }
    }
    delayWrite = (delayWrite + n) % length;
}

void SwitchEngine::applyDelayFade (float* const* channels, int numChannels, int n, float target) noexcept
{
    if (juce::exactlyEqual (delayGain, target))
    {
        if (juce::exactlyEqual (target, 0.0f))
            for (int ch = 0; ch < numChannels; ++ch)
                std::fill (channels[ch], channels[ch] + n, 0.0f);
        return;
    }

    for (int i = 0; i < n; ++i)
    {
        delayGain = stepTowards (delayGain, target, sourceStep);
        const auto g = smooth (delayGain);
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] *= g;
    }
}

void SwitchEngine::process (float* const* channels, int numChannels, int numSamples, const Settings& settings) noexcept
{
    if (maxBlock == 0 || numChannels < 1)
        return;

    numChannels = std::min (numChannels, 2);
    float* chunk[2] {};

    for (int done = 0; done < numSamples;)
    {
        const auto n = std::min (maxBlock, numSamples - done);
        for (int ch = 0; ch < numChannels; ++ch)
            chunk[ch] = channels[ch] + done;

        auto s = settings;
        if (s.position)
            *s.position += done;

        processChunk (chunk, numChannels, n, s);
        done += n;
    }
}

void SwitchEngine::updateMatch (int numSamples, bool snap) noexcept
{
    const auto mix = mixMeter.integrated();
    const auto ref = refMeter.integrated();

    published.mixLufs.store (mix ? (float) *mix : std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);
    published.refLufs.store (ref ? (float) *ref : std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);

    // Silence on either side holds the last gain (PLAN.md, Loudness match).
    if (! mix || ! ref)
        return;

    const auto target = std::clamp ((float) (*mix - *ref), matchMinDb, matchMaxDb);
    if (snap)
    {
        matchDb = target;
        return;
    }

    // A first reading while the reference is heard glides in from 0 dB like any other change.
    if (! matchDb)
        matchDb = 0.0f;

    const auto k = 1.0 - std::exp (-numSamples / (matchTimeConstant * rate));
    *matchDb += (float) (k * (target - *matchDb));
}

void SwitchEngine::processChunk (float* const* channels, int numChannels, int n, const Settings& settings) noexcept
{
    const auto listen = settings.listen && ! settings.bypass && ! settings.offline;
    const auto target = listen ? 1.0f : 0.0f;
    if (settings.offline)
        crossfade = 0.0f;

    const auto silentNow = juce::exactlyEqual (crossfade, 0.0f) && juce::exactlyEqual (target, 0.0f);

    // A new delay (Placement) takes over in silence: the output dips for 10 ms, the delay changes, it comes back.
    const auto wantedDelay = std::clamp (settings.delay, 0, (int) delayLine[0].size() - 1);
    if (delay < 0 || (wantedDelay != delay && juce::exactlyEqual (delayGain, 0.0f)))
        delay = wantedDelay;
    const auto delayGainTarget = wantedDelay == delay ? 1.0f : 0.0f;
    delayMix (channels, numChannels, n);
    const auto readPosition = settings.position ? std::optional<std::int64_t> (*settings.position - delay) : std::nullopt;

    // A new Tap: at once while the mix plays, else after the old one faded out.
    const auto chosen = endpoint.chosenLinkId();
    if (chosen != playing && (silentNow || juce::exactlyEqual (sourceFade, 0.0f)))
    {
        playing = chosen;
        refMeter.reset();
    }
    const auto sourceTarget = chosen == playing ? 1.0f : 0.0f;
    if (silentNow)
        sourceFade = sourceTarget;

    float* ref[2] { refLeft.data(), refRight.data() };
    const auto result = endpoint.read (playing, ref[0], ref[1], n, readPosition, rate);

    if (numChannels == 1)
        for (int i = 0; i < n; ++i)
            ref[0][i] = 0.5f * (ref[0][i] + ref[1][i]);

    mixMeter.process (channels, numChannels, n);
    refMeter.process (ref, numChannels, n);
    updateMatch (n, silentNow);

    const auto endMatchDb = matchDb.value_or (0.0f);
    const auto matchTarget = settings.match ? 1.0f : 0.0f;
    const auto newTrim = dbToGain (settings.trimDb);
    if (! juce::exactlyEqual (newTrim, trimTarget))
    {
        trimStart = trimGain;
        trimTarget = newTrim;
        trimRampLength = trimRampLeft = std::max (1, (int) std::lround (crossfadeSeconds * rate));
    }

    published.matchDb.store (endMatchDb, std::memory_order_relaxed);
    published.linked.store (result.linked, std::memory_order_relaxed);
    published.rateMismatch.store (result.rateMismatch, std::memory_order_relaxed);
    published.rendering.store (settings.offline && settings.listen && ! settings.bypass, std::memory_order_relaxed);
    published.playingLinkId.store (playing, std::memory_order_relaxed);
    if (result.found > 0)
        published.lastFoundNs.store (link::nowNs(), std::memory_order_relaxed);
    behindSamples = result.tapBehind ? std::min (behindSamples + n, behindThreshold) : 0;
    if (behindSamples >= behindThreshold)
        published.lastBehindNs.store (link::nowNs(), std::memory_order_relaxed);

    // Settled on the mix: the input passes untouched (PLAN.md, Identity).
    if (silentNow)
    {
        trimGain = trimTarget;
        trimRampLeft = 0;
        matchWeight = matchTarget;
        blockStartMatchDb = endMatchDb;
        applyDelayFade (channels, numChannels, n, delayGainTarget);
        return;
    }

    // The match drifts slowly: a straight line across the block from where the last one ended.
    const auto matchSlope = (endMatchDb - blockStartMatchDb) / (float) n;

    for (int i = 0; i < n; ++i)
    {
        if (trimRampLeft > 0)
        {
            --trimRampLeft;
            trimGain = trimRampLeft == 0 ? trimTarget
                                         : trimStart + (trimTarget - trimStart) * smooth (1.0f - (float) trimRampLeft / (float) trimRampLength);
        }
        sourceFade = stepTowards (sourceFade, sourceTarget, sourceStep);
        crossfade = stepTowards (crossfade, target, crossfadeStep);
        matchWeight = stepTowards (matchWeight, matchTarget, crossfadeStep);

        const auto weight = juce::exactlyEqual (matchWeight, 1.0f) ? 1.0f : smooth (matchWeight);
        const auto matchGain = juce::exactlyEqual (weight, 0.0f) ? 1.0f : dbToGain (weight * (blockStartMatchDb + matchSlope * (float) (i + 1)));
        const auto fade = juce::exactlyEqual (sourceFade, 1.0f) ? 1.0f : smooth (sourceFade);
        const auto refGain = trimGain * matchGain * fade;

        if (juce::exactlyEqual (crossfade, 1.0f))
        {
            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] = ref[ch][i] * refGain;
            continue;
        }

        const auto angle = smooth (crossfade) * (std::numbers::pi_v<float> * 0.5f);
        const auto toMix = std::cos (angle), toRef = std::sin (angle) * refGain;
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = channels[ch][i] * toMix + ref[ch][i] * toRef;
    }

    blockStartMatchDb = endMatchDb;
    applyDelayFade (channels, numChannels, n, delayGainTarget);
}

} // namespace calcite::switching
