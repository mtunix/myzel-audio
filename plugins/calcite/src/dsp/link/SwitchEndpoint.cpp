#include "dsp/link/SwitchEndpoint.h"

#include "dsp/link/Segment.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace calcite::link
{

namespace
{
    /** A stream-order cursor further behind the Tap than this is stale: it skips to the newest fill. */
    constexpr std::int64_t staleLag = ringFrames / 2;

    Slot* findSlot (std::uint64_t linkId) noexcept
    {
        if (linkId == 0)
            return nullptr;
        if (auto* seg = segment())
            for (auto& s : seg->slots)
                if (stateOf (s.claim.load (std::memory_order_acquire)) == SlotState::active
                    && s.linkId.load (std::memory_order_acquire) == linkId)
                    return &s;
        return nullptr;
    }

    // The atomic_refs read memory this process may write too; const atomic_ref is only C++26.
    template <typename T>
    T loadRelaxed (const T& value) noexcept
    {
        return std::atomic_ref<T> (const_cast<T&> (value)).load (std::memory_order_relaxed);
    }

    /** The name as it stood between two writes; empty if a writer kept it busy throughout. */
    std::string loadName (const Slot& s)
    {
        char copy[nameBytes];
        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const auto before = s.nameSeq.load (std::memory_order_acquire);
            for (int i = 0; i < nameBytes; ++i)
                copy[i] = loadRelaxed (s.name[i]);
            std::atomic_thread_fence (std::memory_order_acquire);
            if ((before & 1u) == 0 && s.nameSeq.load (std::memory_order_relaxed) == before)
            {
                copy[nameBytes - 1] = '\0';
                return copy;
            }
        }
        return {};
    }

    /** One frame by its tag; false (and silence) if the ring holds another one there. */
    bool readFrame (const Slot& s, std::uint64_t want, std::int64_t position, float& left, float& right) noexcept
    {
        const auto index = ringIndex (position);
        const auto& tag = s.tags[index];
        const auto before = tag.load (std::memory_order_acquire);
        const auto l = loadRelaxed (s.data[index][0]);
        const auto r = loadRelaxed (s.data[index][1]);
        std::atomic_thread_fence (std::memory_order_acquire);
        const auto after = tag.load (std::memory_order_relaxed);

        if ((before & ~tagGenerationMask) != want || after != before)
        {
            left = right = 0.0f;
            return false;
        }
        left = l;
        right = r;
        return true;
    }

    /** For a frame readFrame missed: true unless the ring holds a later timeline frame of this epoch
        there (Switch too far behind), so the Tap has not written the position yet (or never wrote
        here). Stream-order frames count: the ring is full of them after a stop. */
    bool notWrittenYet (const Slot& s, std::uint32_t epoch, std::int64_t position) noexcept
    {
        constexpr auto positionMask = (std::uint64_t { 1 } << tagPositionBits) - 1;
        const auto index = ringIndex (position);
        const auto tag = s.tags[index].load (std::memory_order_relaxed);
        const auto ours = makeTag (epoch, Clock::timeline, 0);
        if ((tag & ~tagPositionMask & ~tagGenerationMask) != ours)
            return true;
        const auto ahead = (static_cast<std::uint64_t> (position) - static_cast<std::uint64_t> (tagPosition (tag, index))) & positionMask;
        return ahead != 0 && ahead < (positionMask >> 1);
    }

    /** How far a Tap may run ahead and still have all of it copied: REAPER's 0.62 s and a little. */
    constexpr double aheadSeconds = 0.65;

    /** A Tap that wrote this recently runs; one that did not is muted, suspended or gone. */
    constexpr std::int64_t runningWindowNs = 250'000'000;

    /** Another Switch's longer delay stands while it was asked for this recently. */
    constexpr std::int64_t delayRequestWindowMs = 2'000;
}

std::vector<TapInfo> listTaps()
{
    std::vector<TapInfo> taps;
    if (auto* seg = segment())
        for (int k = 0; k < numSlots; ++k)
        {
            const auto& s = seg->slots[k];
            const auto claim = s.claim.load (std::memory_order_acquire);
            const auto id = s.linkId.load (std::memory_order_acquire);
            if (stateOf (claim) == SlotState::active && id != 0 && ownerIsAlive (ownerOf (claim), s.ownerStart.load (std::memory_order_relaxed)))
                taps.push_back ({ id, loadName (s), ownerOf (claim) == currentProcessId(), k, s.lastWriteNs.load (std::memory_order_relaxed) != 0 });
        }
    return taps;
}

std::int64_t SwitchEndpoint::lastTapWriteNs (std::uint64_t linkId) noexcept
{
    if (const auto* s = findSlot (linkId))
        return s->lastWriteNs.load (std::memory_order_relaxed);
    return 0;
}

void SwitchEndpoint::requestDelay (std::uint64_t linkId, int samples) noexcept
{
    auto* s = findSlot (linkId);
    if (s == nullptr)
        return;

    const auto request = packDelayRequest (nowNs(), std::clamp (samples, 0, (1 << delayRequestBits) - 1));
    const auto standing = s->delayRequest.load (std::memory_order_relaxed);
    if (requestedDelay (standing) > samples && requestedAtMs (request) - requestedAtMs (standing) < delayRequestWindowMs)
        return;
    s->delayRequest.store (request, std::memory_order_relaxed);
}

void SwitchEndpoint::prepare (double sampleRate)
{
    const auto wanted = static_cast<std::uint64_t> (std::ceil (aheadSeconds * sampleRate));
    const auto size = static_cast<size_t> (std::min<std::uint64_t> (std::bit_ceil (wanted), ringFrames));
    ahead = {};
    ahead.left.resize (size);
    ahead.right.resize (size);
}

/** Copies on from where the last block stopped, faster than the song runs but never a whole lead in one block. */
void SwitchEndpoint::readAhead (const Slot& s, std::int64_t position, int numSamples) noexcept
{
    const auto end = position + numSamples;
    if (ahead.until < end)
        ahead.from = ahead.until = end;

    const auto limit = std::min (end + ahead.size(), ahead.until + 2 * numSamples + 256);
    for (; ahead.until < limit; ++ahead.until)
    {
        const auto i = ahead.index (ahead.until);
        if (! readFrame (s, makeTag (ahead.epoch, Clock::timeline, ahead.until), ahead.until, ahead.left[i], ahead.right[i]))
            break;
    }
    ahead.next = end;
}

ReadResult SwitchEndpoint::read (std::uint64_t linkId, float* left, float* right, int numSamples, std::optional<std::int64_t> timelinePosition, double sampleRate) noexcept
{
    ReadResult result;
    auto* s = findSlot (linkId);

    std::fill (left, left + numSamples, 0.0f);
    std::fill (right, right + numSamples, 0.0f);

    if (s == nullptr)
    {
        cursorValid = false;
        return result;
    }

    result.linked = true;
    s->lastReadNs.store (nowNs(), std::memory_order_relaxed);

    const auto epoch = s->epoch.load (std::memory_order_acquire);
    double tapRate;
    const auto rateBits = s->rateBits.load (std::memory_order_relaxed);
    std::memcpy (&tapRate, &rateBits, sizeof tapRate);

    if (rateBits != 0 && std::abs (tapRate - sampleRate) > 0.5)
    {
        result.rateMismatch = true;
        return result;
    }

    // The slot may have changed hands while it was read (its Tap went, another one claimed it):
    // the new owner clears the link ID before it writes, so a second look tells.
    const auto stillOurs = [&]
    {
        std::atomic_thread_fence (std::memory_order_acquire);
        return stateOf (s->claim.load (std::memory_order_relaxed)) == SlotState::active
            && s->linkId.load (std::memory_order_relaxed) == linkId
            && s->epoch.load (std::memory_order_relaxed) == epoch;
    };
    const auto dropped = [&]
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
        result.found = 0;
        result.linked = false;
        cursorValid = false;
        ahead.linkId = 0;
        return result;
    };

    if (timelinePosition)
    {
        cursorValid = false;
        if (*timelinePosition != ahead.next || ahead.linkId != linkId || ahead.epoch != epoch)
        {
            ahead.from = ahead.until = *timelinePosition;
            ahead.linkId = linkId;
            ahead.epoch = epoch;
        }
        auto missedAhead = false;
        for (int i = 0; i < numSamples; ++i)
        {
            const auto position = *timelinePosition + i;
            if (readFrame (*s, makeTag (epoch, Clock::timeline, position), position, left[i], right[i]))
            {
                ++result.found;
            }
            else if (ahead.holds (position))
            {
                left[i] = ahead.left[ahead.index (position)];
                right[i] = ahead.right[ahead.index (position)];
                ++result.found;
            }
            else if (! missedAhead)
            {
                missedAhead = notWrittenYet (*s, epoch, position);
            }
        }
        readAhead (*s, *timelinePosition, numSamples);
        result.tapBehind = missedAhead && nowNs() - s->lastWriteNs.load (std::memory_order_relaxed) < runningWindowNs;
        return stillOurs() ? result : dropped();
    }

    // Stopped: a FIFO in stream order, each Switch with its own cursor (dsp/NOTES.md, Stopped).
    const auto head = s->freeHead.load (std::memory_order_acquire);
    if (! cursorValid || streamLinkId != linkId || streamEpoch != epoch || cursor > head || head - cursor > staleLag)
    {
        cursor = std::max<std::int64_t> (0, head - numSamples);
        cursorValid = true;
        streamLinkId = linkId;
        streamEpoch = epoch;
    }

    const auto available = static_cast<int> (std::min<std::int64_t> (numSamples, head - cursor));
    for (int i = 0; i < available; ++i)
    {
        const auto position = cursor + i;
        result.found += readFrame (*s, makeTag (epoch, Clock::stream, position), position, left[i], right[i]) ? 1 : 0;
    }
    cursor += available;
    return stillOurs() ? result : dropped();
}

} // namespace calcite::link
