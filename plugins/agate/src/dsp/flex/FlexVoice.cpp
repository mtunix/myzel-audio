#include "dsp/flex/FlexVoice.h"

#include "dsp/player/Player.h"
#include "dsp/stream/HalfBand.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <bit>
#include <cmath>

#if defined(__GLIBC__)
    #include <malloc.h>
#endif

namespace agate::flex
{

namespace
{
    constexpr int padFrames = stream::padFrames;

    // The FIFO covers a tick and a fade at the player's ratio cap (4) on a 192 kHz host: 6 ms there is
    // 1 152 samples. Sized once, so a slot fits every host rate (NOTES.md, Memory and threads).
    constexpr double ratioCap = 4.0;
    constexpr int fadeCapSamples = 1152;

    int adjustOf (engine::FlexType type) noexcept { return type == engine::FlexType::tonal ? 1 : -1; }

    std::int64_t heapInUse() noexcept
    {
       #if defined(__GLIBC__)
        const auto m = mallinfo2();
        return (std::int64_t) (m.uordblks + m.hblkhd);     // large blocks are mmapped, outside uordblks
       #else
        return 0;
       #endif
    }
} // namespace

int grainHop (engine::FlexType type, double fileRate) noexcept
{
    const auto rate = (unsigned) std::max (1L, std::lround (fileRate));
    return 1 << (std::bit_width (rate) - 1 - 6 + adjustOf (type));
}

//==============================================================================
std::unique_ptr<FlexVoice> FlexVoice::make (const Config& c, int index)
{
    return acceptsFileRate (c.fileRate) ? std::unique_ptr<FlexVoice> (new FlexVoice (c, index)) : nullptr;
}

FlexVoice::FlexVoice (const Config& c, int index)
    : cfg (c), slot (index)
{
    cfg.channels = std::clamp (cfg.channels, 1, 2);
    const auto rate = (int) std::lround (cfg.fileRate);

    const auto heapBefore = heapInUse();
    stretcher = std::make_unique<Stretcher> (Bungee::SampleRates { rate, rate }, cfg.channels, adjustOf (cfg.type));
    const auto stretcherBytes = std::max<std::int64_t> (0, heapInUse() - heapBefore);

    hop = grainHop (cfg.type, cfg.fileRate);
    half = 4 * hop;
    maxInput = stretcher->maxInputFrameCount();
    jassert (2 * half <= maxInput);

    // The stagger (NOTES.md, Grain scheduling): sixteen slots refill in sixteen different ticks of a hop.
    leadFrames = (slot % 16) * hop / 16 / player::tickSamples * player::tickSamples;

    const auto maxOut = 4 * hop + 1;
    const auto needed = 2 * padFrames + 3 * maxOut + (int) std::ceil (1.25 * ratioCap * (player::tickSamples + fadeCapSamples)) + 256 + leadFrames;
    ringFrames = (std::int64_t) std::bit_ceil ((unsigned) needed);

    scratch.assign ((size_t) (cfg.channels * maxInput), 0.0f);
    stageFrames = 1024;
    for (int ch = 0; ch < cfg.channels; ++ch)
    {
        even[(size_t) ch].assign ((size_t) (ringFrames + stream::ringGuardFrames), 0.0f);
        odd[(size_t) ch].assign ((size_t) (ringFrames + stream::ringGuardFrames), 0.0f);
        stageE[(size_t) ch].assign ((size_t) (stageFrames + 2 * stream::halfBand::margin + stream::halfBand::block), 0.0f);
        stageO[(size_t) ch].assign ((size_t) (stageFrames + stream::halfBand::block), 0.0f);
    }

    ring = std::make_unique<stream::StreamRing>();
    for (int ch = 0; ch < cfg.channels; ++ch)
    {
        ring->even[(size_t) ch] = even[(size_t) ch].data();
        ring->odd[(size_t) ch] = odd[(size_t) ch].data();
    }
    ring->frames = ringFrames;
    ring->direction.store (1);
    ring->state.store (stream::StreamRing::State::active);

    fifoData.fileRate = cfg.fileRate;
    fifoData.channels = cfg.channels;
    fifoData.frames = (std::int64_t (1) << 31) - 2 * padFrames;
    fifoData.ready.store (true);

    // The half-band's taps are made once per process: here, never first on the audio thread.
    (void) stream::halfBand::tap (0);

    const auto floats = (std::int64_t) (scratch.size() + (stageE[0].size() + stageO[0].size()) * (size_t) cfg.channels)
                      + 2 * cfg.channels * (ringFrames + stream::ringGuardFrames);
    bytes = stretcherBytes + (std::int64_t) sizeof (float) * floats;
}

FlexVoice::~FlexVoice() = default;

//==============================================================================
Supply FlexVoice::start (const Start& s) noexcept
{
    source = s.source;
    timeline.start (s.region, s.offset);

    // Frames before the zone's start are silence; plane O there is made from them as any other.
    ringStart = -(std::int64_t) (padFrames + 64);
    for (auto f = ringStart - stream::halfBand::margin; f < 0; ++f)
        for (int ch = 0; ch < cfg.channels; ++ch)
            writeEven (f, ch, 0.0f);

    evenEnd = 0;
    oddEnd = ringStart;
    ring->lo.store (ringStart, std::memory_order_release);
    ring->hi.store (ringStart, std::memory_order_release);
    ring->readFrame.store (0, std::memory_order_relaxed);

    started = false;
    endIndex = Timeline::unknown;
    grainCount = 0;
    historyCount = 0;
    want = {};

    request = {};
    request.position = 0.0;
    request.speed = std::clamp (s.speed, 1.0 / 256.0, 256.0);
    request.pitch = std::clamp (s.pitch, 1.0, 4.0);
    request.reset = true;
    request.resampleMode = resampleMode_autoOut;
    stretcher->preroll (request);

    return refill (0, s.ratio, s.speed, s.pitch, s.fadeSamples);
}

std::int64_t FlexVoice::needFor (std::int64_t readFrame, double ratio, int fadeSamples) const noexcept
{
    const auto reach = std::ceil (1.25 * std::clamp (ratio, 0.0, ratioCap) * (double) (player::tickSamples + std::clamp (fadeSamples, 0, fadeCapSamples)));
    return readFrame + padFrames + (std::int64_t) reach + 2 + leadFrames;
}

Supply FlexVoice::refill (std::int64_t readFrame, double ratio, double speed, double pitch, int fadeSamples, bool planeO) noexcept
{
    nextSpeed = std::clamp (speed, 1.0 / 256.0, 256.0);
    nextPitch = std::clamp (pitch, 1.0, 4.0);

    const auto target = needFor (readFrame, ratio, fadeSamples);
    auto supply = Supply::enough;
    for (int i = 0; covered() < target; ++i)
    {
        // The next grain's output and the half-band's lag must fit above what the player still reads.
        const auto lo = ring->lo.load (std::memory_order_acquire);
        if (i >= maxGrainsPerRefill || evenEnd + 4 * hop + 1 > lo + ringFrames)
        {
            supply = Supply::starved;
            break;
        }

        if (supply = grain(); supply != Supply::enough)
            break;
    }

    // Plane O the player passed while it copied is never read: it starts at the trailing edge.
    if (planeO)
    {
        oddEnd = std::max (oddEnd, ring->lo.load (std::memory_order_acquire));
        makeOdd();
    }
    ring->hi.store (covered(), std::memory_order_release);
    return supply;
}

Supply FlexVoice::grain() noexcept
{
    request.speed = nextSpeed;
    request.pitch = nextPitch;

    // Bungee centres the chunk on the rounded position (Grain.cpp); read it before telling Bungee, so a
    // grain whose frames are not there yet leaves the stretcher untouched.
    const auto begin = (std::int64_t) std::llround (request.position) - half;
    const auto width = 2 * half;
    std::array<float*, 2> dst { scratch.data(), cfg.channels > 1 ? scratch.data() + maxInput : nullptr };

    Timeline::ReadResult read;
    if (! timeline.read (source, begin, width, dst, cfg.channels, read))
    {
        want = read.want;
        return Supply::needData;
    }

    if (read.lowest <= read.highest)
        source.keep (read.lowest, read.highest + 1);

    const auto chunk = stretcher->specifyGrain (request, 0.0);
    if (chunk.begin != begin || chunk.end != begin + width)
    {
        jassertfalse;
        read.muteHead = chunk.end - chunk.begin;
        read.muteTail = 0;
    }

    stretcher->analyseGrain (scratch.data(), maxInput, read.muteHead, read.muteTail);

    Bungee::OutputChunk out {};
    stretcher->synthesiseGrain (out);

    // After a reset the first two chunks still blend the grains of the slot's last note, at their
    // positions (NOTES.md, As built in M5); a fresh slot's are NaN and dropped all the same.
    if (grainCount >= 2)
        push (out.data, out.channelStride, out.frameCount, out.request[0]->position, out.request[1]->position);
    stretcher->next (request);
    ++grainCount;
    return Supply::enough;
}

void FlexVoice::push (const float* data, std::intptr_t stride, int frames, double p0, double p1) noexcept
{
    const auto valid = ! std::isnan (p0) && ! std::isnan (p1);
    const auto first = evenEnd;
    const auto end = timeline.end();

    for (int j = 0; j < frames; ++j)
    {
        const auto position = valid ? p0 + (p1 - p0) * (double) j / (double) frames : std::numeric_limits<double>::quiet_NaN();

        // The pre-roll's output before the zone's start is dropped: the first frame out is the start (NOTES.md, Note-on).
        if (! started)
        {
            if (! valid || position < 0.0)
                continue;
            started = true;
        }

        if (endIndex == Timeline::unknown && end != Timeline::unknown && valid && position >= (double) end)
            endIndex = evenEnd;

        for (int ch = 0; ch < cfg.channels; ++ch)
            writeEven (evenEnd, ch, data[(std::intptr_t) j + ch * stride]);
        ++evenEnd;
    }

    if (evenEnd > first && valid)
    {
        auto& h = history[(size_t) (historyCount++ % historySize)];
        h.index = first;
        h.fileFrame = timeline.fileFrame ((std::int64_t) std::llround (p0));
    }
}

void FlexVoice::writeEven (std::int64_t frame, int channel, float value) noexcept
{
    const auto s = frame & (ringFrames - 1);
    auto* e = even[(size_t) channel].data();
    e[s] = value;
    if (s < stream::ringGuardFrames)
        e[ringFrames + s] = value;
}

void FlexVoice::makeOdd() noexcept
{
    using namespace stream::halfBand;

    // O[i] reads E[i − 47 … i + 48]: plane O follows plane E by the half-band's margin.
    const auto target = evenEnd - margin;
    const auto mask = ringFrames - 1;

    while (oddEnd < target)
    {
        const auto n = (int) std::min<std::int64_t> (target - oddEnd, stageFrames);
        const auto from = oddEnd - (margin - 1);
        const auto staged = roundUp (n) + 2 * margin - 1;

        for (int ch = 0; ch < cfg.channels; ++ch)
        {
            const auto* e = even[(size_t) ch].data();
            auto* stage = stageE[(size_t) ch].data();
            for (int i = 0; i < staged; ++i)
            {
                const auto f = from + i;
                stage[i] = f < evenEnd ? e[f & mask] : 0.0f;
            }

            computeOdd (stage + (margin - 1), stageO[(size_t) ch].data(), n);

            auto* o = odd[(size_t) ch].data();
            const auto* made = stageO[(size_t) ch].data();
            for (int i = 0; i < n; ++i)
            {
                const auto s = (oddEnd + i) & mask;
                o[s] = made[i];
                if (s < stream::ringGuardFrames)
                    o[ringFrames + s] = made[i];
            }
        }

        oddEnd += n;
    }
}

//==============================================================================
void FlexVoice::setLoop (const player::LoopSpec& l) noexcept { timeline.setLoop (l); }
void FlexVoice::release() noexcept { timeline.release(); }

bool FlexVoice::finished (std::int64_t readFrame) const noexcept
{
    // The grains that read the zone's last frames ring out for one transform (8 hops) after them.
    return endIndex != Timeline::unknown && readFrame >= endIndex + 8 * hop;
}

player::Pos FlexVoice::filePosition (player::Pos readPosition) const noexcept
{
    const auto index = player::intOf (readPosition);
    const auto kept = std::min (historyCount, historySize);
    std::int64_t best = 0;
    bool found = false;

    for (int i = 1; i <= kept; ++i)
    {
        const auto& h = history[(size_t) ((historyCount - i) % historySize)];
        if (h.index <= index)
            return player::wholePos (h.fileFrame);
        best = h.fileFrame;
        found = true;
    }
    return player::wholePos (found ? best : 0);
}

void FlexVoice::stop() noexcept
{
    source = {};
}

} // namespace agate::flex
