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
    for (auto& slot : slots)
    {
        slot.endpoint.prepare (sampleRate);
        slot.left.assign ((size_t) maxBlock, 0.0f);
        slot.right.assign ((size_t) maxBlock, 0.0f);
        slot.meter.prepare (sampleRate, matchWindowSeconds);
    }
    for (auto& line : delayLine)
        line.assign ((size_t) std::max (0, maximumDelay) + 1, 0.0f);
    positionLine.assign (delayLine[0].size(), stopped);
    runs.assign ((size_t) maxBlock, {});
    // A host that runs a long block out of order once has no late Tap yet.
    behindThreshold = std::max ((int) std::lround (behindSeconds * sampleRate), 2 * std::max (0, maximumDelay));
    mixMeter.prepare (sampleRate, matchWindowSeconds);
    crossfadeStep = static_cast<float> (1.0 / (crossfadeSeconds * sampleRate));
    sourceStep = static_cast<float> (1.0 / (sourceFadeSeconds * sampleRate));
    reset();
}

void SwitchEngine::reset()
{
    mixMeter.reset();
    for (auto& slot : slots)
    {
        slot.meter.reset();
        slot.playing = slot.endpoint.chosenLinkId();
        slot.sourceFade = 1.0f;
        slot.level = 0.0f;
        slot.matchDb.reset();
        slot.blockStartMatchDb = 0.0f;
        slot.trimGain = slot.trimStart = slot.trimTarget = 1.0f;
        slot.trimRampLeft = slot.trimRampLength = 0;
        slot.behindSamples = 0;
    }
    mixLevel = 1.0f;
    fadeTarget = -1;
    matchWeight = 1.0f;
    for (auto& line : delayLine)
        std::fill (line.begin(), line.end(), 0.0f);
    std::fill (positionLine.begin(), positionLine.end(), stopped);
    delayWrite = 0;
    delay = -1;
    delayGain = 1.0f;
}

void SwitchEngine::delayPositions (std::optional<std::int64_t> position, int n) noexcept
{
    const auto length = (int) positionLine.size();
    numRuns = 0;
    if (delay == 0)
        runs[(size_t) numRuns++] = { position, n };

    for (int i = 0, w = delayWrite; i < n; ++i)
    {
        positionLine[(size_t) w] = position ? *position + i : stopped;
        if (delay > 0)
        {
            const auto p = positionLine[(size_t) (w >= delay ? w - delay : w - delay + length)];
            auto* last = numRuns > 0 ? &runs[(size_t) numRuns - 1] : nullptr;
            if (last != nullptr && p == (last->position ? *last->position + last->length : stopped))
                ++last->length;
            else
                runs[(size_t) numRuns++] = { p == stopped ? std::nullopt : std::optional<std::int64_t> (p), 1 };
        }
        if (++w == length)
            w = 0;
    }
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

void SwitchEngine::updateMatch (Slot& slot, std::optional<double> mix, int numSamples, bool snap) noexcept
{
    const auto ref = slot.meter.integrated();

    // Silence on either side holds the last gain (PLAN.md, Loudness match); a new Tap has none to hold (readSlot).
    if (! mix || ! ref)
        return;

    const auto target = std::clamp ((float) (*mix - *ref), matchMinDb, matchMaxDb);
    if (snap)
    {
        slot.matchDb = target;
        return;
    }

    // A first reading while the reference is heard glides in from 0 dB like any other change.
    if (! slot.matchDb)
        slot.matchDb = 0.0f;

    const auto k = 1.0 - std::exp (-numSamples / (matchTimeConstant * rate));
    *slot.matchDb += (float) (k * (target - *slot.matchDb));
}

void SwitchEngine::readSlot (Slot& slot, ReferenceReadouts& out, int numChannels, int n, bool inaudible) noexcept
{
    // A new Tap: at once while the slot is not heard, else after the old one faded out.
    const auto chosen = slot.endpoint.chosenLinkId();
    if (chosen != slot.playing && (inaudible || juce::exactlyEqual (slot.sourceFade, 0.0f)))
    {
        slot.playing = chosen;
        slot.meter.reset();
        slot.matchDb.reset();   // the old Tap's; its fade is over, so the gain may jump
        slot.blockStartMatchDb = 0.0f;
    }
    const auto sourceTarget = chosen == slot.playing ? 1.0f : 0.0f;
    if (inaudible)
        slot.sourceFade = sourceTarget;

    float* ref[2] { slot.left.data(), slot.right.data() };

    // An empty slot costs nothing but, while heard, its silence.
    if (slot.playing == 0)
    {
        if (! inaudible)
        {
            std::fill (ref[0], ref[0] + n, 0.0f);
            std::fill (ref[1], ref[1] + n, 0.0f);
        }
        out.lufs.store (std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);
        out.linked.store (false, std::memory_order_relaxed);
        out.rateMismatch.store (false, std::memory_order_relaxed);
        out.playingLinkId.store (0, std::memory_order_relaxed);
        slot.behindSamples = 0;
        return;
    }

    // More than one run only where the play position jumped a delay ago (dsp/NOTES.md, Placement).
    link::ReadResult result;
    result.linked = true;
    for (int r = 0, done = 0; r < numRuns; ++r)
    {
        const auto& run = runs[(size_t) r];
        const auto part = slot.endpoint.read (slot.playing, ref[0] + done, ref[1] + done, run.length, run.position, rate);
        result.found += part.found;
        result.linked = result.linked && part.linked;
        result.rateMismatch = result.rateMismatch || part.rateMismatch;
        result.tapBehind = result.tapBehind || part.tapBehind;
        done += run.length;
    }

    if (numChannels == 1)
        for (int i = 0; i < n; ++i)
            ref[0][i] = 0.5f * (ref[0][i] + ref[1][i]);

    slot.meter.process (ref, numChannels, n);

    const auto lufs = slot.meter.integrated();
    out.lufs.store (lufs ? (float) *lufs : std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);
    out.linked.store (result.linked, std::memory_order_relaxed);
    out.rateMismatch.store (result.rateMismatch, std::memory_order_relaxed);
    out.playingLinkId.store (slot.playing, std::memory_order_relaxed);
    if (result.found > 0)
        out.lastFoundNs.store (link::nowNs(), std::memory_order_relaxed);
    slot.behindSamples = result.tapBehind ? std::min (slot.behindSamples + n, behindThreshold) : 0;
    if (slot.behindSamples >= behindThreshold)
        out.lastBehindNs.store (link::nowNs(), std::memory_order_relaxed);
}

void SwitchEngine::processChunk (float* const* channels, int numChannels, int n, const Settings& settings) noexcept
{
    const auto heard = settings.listen && ! settings.bypass && ! settings.offline ? std::clamp (settings.reference, 0, numReferences - 1) : -1;
    if (settings.offline)
    {
        mixLevel = 1.0f;
        fadeTarget = -1;
        for (auto& slot : slots)
            slot.level = 0.0f;
    }

    // Every crossfade starts from a settled state, so no level turns round mid-ramp (a corner, a click).
    const auto landed = [this] { return juce::exactlyEqual (fadeTarget < 0 ? mixLevel : slots[(size_t) fadeTarget].level, 1.0f); };
    if (landed())
        fadeTarget = heard;

    std::array<bool, numReferences> inaudible {};
    auto settledOnMix = heard < 0 && fadeTarget < 0 && juce::exactlyEqual (mixLevel, 1.0f);
    for (int k = 0; k < numReferences; ++k)
    {
        inaudible[(size_t) k] = heard != k && fadeTarget != k && juce::exactlyEqual (slots[(size_t) k].level, 0.0f);
        settledOnMix = settledOnMix && inaudible[(size_t) k];
    }

    // A new delay (Placement) takes over in silence: the output dips for 10 ms, the delay changes, it comes back.
    const auto wantedDelay = std::clamp (settings.delay, 0, (int) delayLine[0].size() - 1);
    if (delay < 0 || (wantedDelay != delay && juce::exactlyEqual (delayGain, 0.0f)))
        delay = wantedDelay;
    const auto delayGainTarget = wantedDelay == delay ? 1.0f : 0.0f;
    delayPositions (settings.position, n);
    delayMix (channels, numChannels, n);

    mixMeter.process (channels, numChannels, n);
    const auto mix = mixMeter.integrated();
    published.mixLufs.store (mix ? (float) *mix : std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);
    published.rendering.store (settings.offline && settings.listen && ! settings.bypass, std::memory_order_relaxed);

    // Every slot is read and measured whatever is heard, so its match is ready when it is chosen.
    std::array<float, numReferences> endMatchDb {}, matchSlope {};
    for (int k = 0; k < numReferences; ++k)
    {
        auto& slot = slots[(size_t) k];
        auto& out = published.references[(size_t) k];
        const auto quiet = inaudible[(size_t) k];

        readSlot (slot, out, numChannels, n, quiet);
        updateMatch (slot, mix, n, quiet);
        endMatchDb[(size_t) k] = slot.matchDb.value_or (0.0f);
        out.matchDb.store (slot.matchDb.value_or (std::numeric_limits<float>::quiet_NaN()), std::memory_order_relaxed);

        const auto newTrim = dbToGain (settings.trimDb[(size_t) k]);
        if (quiet)
        {
            slot.trimGain = slot.trimTarget = newTrim;
            slot.trimRampLeft = 0;
            slot.blockStartMatchDb = endMatchDb[(size_t) k];
        }
        else if (! juce::exactlyEqual (newTrim, slot.trimTarget))
        {
            slot.trimStart = slot.trimGain;
            slot.trimTarget = newTrim;
            slot.trimRampLength = slot.trimRampLeft = std::max (1, (int) std::lround (crossfadeSeconds * rate));
        }
        // The match drifts slowly: a straight line across the block from where the last one ended.
        matchSlope[(size_t) k] = (endMatchDb[(size_t) k] - slot.blockStartMatchDb) / (float) n;
    }

    const auto matchTarget = settings.match ? 1.0f : 0.0f;

    // Settled on the mix: the input passes untouched (PLAN.md, Identity).
    if (settledOnMix)
    {
        matchWeight = matchTarget;
        applyDelayFade (channels, numChannels, n, delayGainTarget);
        return;
    }

    constexpr auto quarterTurn = std::numbers::pi_v<float> * 0.5f;
    // Each source's gain is sin (90° × its level on a raised cosine); between two of them, whose levels
    // add to 1, that is the equal-power crossfade, since the raised cosine is symmetric.
    const auto levelGain = [] (float level)
    {
        return juce::exactlyEqual (level, 1.0f) ? 1.0f : std::sin (smooth (level) * quarterTurn);
    };

    for (int i = 0; i < n; ++i)
    {
        if (fadeTarget != heard && landed())
            fadeTarget = heard;
        matchWeight = stepTowards (matchWeight, matchTarget, crossfadeStep);
        mixLevel = stepTowards (mixLevel, fadeTarget < 0 ? 1.0f : 0.0f, crossfadeStep);
        const auto weight = juce::exactlyEqual (matchWeight, 1.0f) ? 1.0f : smooth (matchWeight);

        float out[2] {};
        auto any = false;

        // Settled on a reference there is no mix term at all: a NaN in the mix cannot leak in.
        if (! juce::exactlyEqual (mixLevel, 0.0f))
        {
            const auto g = levelGain (mixLevel);
            for (int ch = 0; ch < numChannels; ++ch)
                out[ch] = channels[ch][i] * g;
            any = true;
        }

        for (int k = 0; k < numReferences; ++k)
        {
            auto& slot = slots[(size_t) k];
            if (inaudible[(size_t) k])
                continue;

            if (slot.trimRampLeft > 0)
            {
                --slot.trimRampLeft;
                slot.trimGain = slot.trimRampLeft == 0 ? slot.trimTarget
                                                       : slot.trimStart + (slot.trimTarget - slot.trimStart) * smooth (1.0f - (float) slot.trimRampLeft / (float) slot.trimRampLength);
            }
            slot.sourceFade = stepTowards (slot.sourceFade, slot.endpoint.chosenLinkId() == slot.playing ? 1.0f : 0.0f, sourceStep);
            slot.level = stepTowards (slot.level, fadeTarget == k ? 1.0f : 0.0f, crossfadeStep);
            if (juce::exactlyEqual (slot.level, 0.0f))
                continue;

            const auto matchGain = juce::exactlyEqual (weight, 0.0f) ? 1.0f
                                                                      : dbToGain (weight * (slot.blockStartMatchDb + matchSlope[(size_t) k] * (float) (i + 1)));
            const auto fade = juce::exactlyEqual (slot.sourceFade, 1.0f) ? 1.0f : smooth (slot.sourceFade);
            const auto g = slot.trimGain * matchGain * fade * levelGain (slot.level);

            const float ref[2] { slot.left[(size_t) i], slot.right[(size_t) i] };
            for (int ch = 0; ch < numChannels; ++ch)
                out[ch] = any ? out[ch] + ref[ch] * g : ref[ch] * g;
            any = true;
        }

        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = out[ch];
    }

    for (int k = 0; k < numReferences; ++k)
        slots[(size_t) k].blockStartMatchDb = endMatchDb[(size_t) k];
    applyDelayFade (channels, numChannels, n, delayGainTarget);
}

} // namespace calcite::switching
