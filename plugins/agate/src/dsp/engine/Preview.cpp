#include "dsp/engine/Preview.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace agate::engine
{

PreviewVoice::PreviewVoice() = default;

PreviewVoice::~PreviewVoice()
{
    if (active && source != nullptr)
        source->stop();
}

void PreviewVoice::prepare (player::PlayerFactory& players, stream::StreamPort* port, double rate, int maxBlock)
{
    if (active && source != nullptr)
        source->stop();

    source = std::make_unique<stream::VoiceSource> (players.create(), port);
    for (auto& s : scratch)
        s.assign ((size_t) std::max (1, maxBlock), 0.0f);

    hostRate = rate;
    stopFade = std::max (1, (int) std::lround (stopFadeSeconds * rate));
    loopFade = std::max (1, (int) std::lround (loopEndFadeSeconds * rate));

    // Whatever was queued is dropped: its serials are released.
    for (auto r = readIndex.load(); r != writeIndex.load(); r = (r + 1) % queueSize)
        if (! commands[(size_t) r].stop)
            taken = std::max (taken, commands[(size_t) r].start.serial);
    readIndex.store (writeIndex.load());

    active = hasNext = fading = false;
    appliedLevel = level.load (std::memory_order_relaxed);
    soundingSerial.store (0);
    publish();
}

bool PreviewVoice::post (const PreviewStart& s) noexcept
{
    const auto w = writeIndex.load (std::memory_order_relaxed);
    const auto after = (w + 1) % queueSize;
    if (after == readIndex.load (std::memory_order_acquire))
        return false;

    commands[(size_t) w] = { false, s };
    writeIndex.store (after, std::memory_order_release);
    return true;
}

bool PreviewVoice::postStop() noexcept
{
    const auto w = writeIndex.load (std::memory_order_relaxed);
    const auto after = (w + 1) % queueSize;
    if (after == readIndex.load (std::memory_order_acquire))
        return false;

    commands[(size_t) w] = { true, {} };
    writeIndex.store (after, std::memory_order_release);
    return true;
}

void PreviewVoice::publish() noexcept
{
    inUse.store (active ? current.serial : hasNext ? next.serial : taken + 1, std::memory_order_release);
}

void PreviewVoice::begin (const PreviewStart& s) noexcept
{
    current = s;
    if (source == nullptr || s.data == nullptr || ! s.data->isReady() || s.region.end <= s.region.start)
        return;

    const auto direction = s.region.reverse ? -1 : 1;
    const auto playFrom = s.region.reverse ? s.region.end - 1 : s.region.start;

    flex::Voice* slot = s.flexPool != nullptr ? s.flexPool->acquire (s.flexConfig) : nullptr;
    if (slot != nullptr)
    {
        source->openFlex (*s.data, s.rings, playFrom, direction, *s.flexPool, *slot);
        source->setFlexControl (s.flexSpeed, hostRate, false, stopFade);
    }
    else
    {
        source->open (*s.data, s.rings, playFrom, direction);
    }

    player::StartParams p;
    p.region = s.region;
    p.tier = player::Tier::standard;
    p.ratio = s.ratio;
    source->start (p);

    active = true;
    fading = false;
    untilTick = 0;
    elapsed = 0;
    loopLimit = s.loopSeconds > 0.0 && s.region.loop.mode != player::LoopMode::off ? (std::int64_t) std::llround (s.loopSeconds * hostRate) : 0;
    soundingSerial.store (s.serial, std::memory_order_relaxed);
}

void PreviewVoice::beginFade (int samples) noexcept
{
    // A fade begun during a longer one continues from where that one is.
    fadeStart = fading ? fadeStart * (float) (0.5 * (1.0 + std::cos (std::numbers::pi * (double) fadeDone / (double) fadeLength))) : 1.0f;
    fading = true;
    fadeLength = std::max (1, samples);
    fadeDone = 0;
}

void PreviewVoice::end() noexcept
{
    source->stop();
    active = fading = false;
    soundingSerial.store (0, std::memory_order_relaxed);
}

void PreviewVoice::process (float* left, float* right, int numSamples, bool hostStopped, bool offline) noexcept
{
    auto stopAsked = false;
    for (auto r = readIndex.load (std::memory_order_relaxed); r != writeIndex.load (std::memory_order_acquire);)
    {
        const auto& c = commands[(size_t) r];
        if (c.stop)
        {
            stopAsked = true;
            hasNext = false;
        }
        else
        {
            // An older start still queued never plays: the newest click wins.
            next = c.start;
            hasNext = true;
            taken = std::max (taken, c.start.serial);
        }
        r = (r + 1) % queueSize;
        readIndex.store (r, std::memory_order_release);
    }

    if (offline)
        hasNext = false;

    // A stop during the looping zone's 100 ms release still ends within the 2 ms.
    if (active && (stopAsked || hostStopped || offline || hasNext) && (! fading || fadeLength - fadeDone > stopFade))
        beginFade (stopFade);

    const auto target = level.load (std::memory_order_relaxed);
    const auto from = appliedLevel;
    appliedLevel = target;

    for (int i = 0; i < numSamples;)
    {
        if (! active)
        {
            if (! hasNext)
                break;
            hasNext = false;
            begin (next);
            if (! active)
                continue;
        }

        if (untilTick == 0)
        {
            source->beginTick (current.ratio);
            untilTick = player::tickSamples;
            if (! fading && source->ahead (current.ratio, stopFade, false) == stream::VoiceSource::Ahead::fade)
                beginFade (stopFade);
            if (! fading && loopLimit > 0 && elapsed >= loopLimit)
            {
                source->release();
                beginFade (loopFade);
            }
        }

        auto n = std::min (numSamples - i, untilTick);
        if (fading)
            n = std::min (n, fadeLength - fadeDone);

        std::array<float*, 2> out { scratch[0].data(), scratch[1].data() };
        source->render (out.data(), n);

        const auto stereo = (current.flexPool != nullptr ? current.flexConfig.channels : current.data->channels) >= 2;
        const auto* a = scratch[0].data();
        const auto* b = stereo ? scratch[1].data() : a;
        const auto step = (target - from) / (float) numSamples;

        for (int k = 0; k < n; ++k)
        {
            auto g = current.gain * (from + step * (float) (i + k + 1));
            if (fading)
            {
                const auto x = (double) (fadeDone + k + 1) / (double) fadeLength;
                g *= fadeStart * (float) (0.5 * (1.0 + std::cos (std::numbers::pi * x)));
            }
            left[i + k] += a[k] * g;
            right[i + k] += b[k] * g;
        }

        i += n;
        untilTick -= n;
        elapsed += n;

        if (fading)
        {
            fadeDone += n;
            if (fadeDone >= fadeLength)
                end();
        }
        else if (source->finished())
        {
            end();
        }
    }

    publish();
}

} // namespace agate::engine
