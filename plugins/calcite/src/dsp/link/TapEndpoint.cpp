#include "dsp/link/TapEndpoint.h"

#include "dsp/link/Segment.h"

#include <algorithm>
#include <cstring>

namespace calcite::link
{

namespace
{
    constexpr std::int64_t readWindowNs = 1'000'000'000;

    /** Counted in calls, not in time: after a stalled message thread the Tap may look before Switch has asked again. */
    constexpr int pollsBeforeLapse = 8;

    bool slotIsLive (const Slot& s)
    {
        const auto claim = s.claim.load (std::memory_order_acquire);
        return stateOf (claim) == SlotState::active && ownerIsAlive (ownerOf (claim), s.ownerStart.load (std::memory_order_relaxed));
    }

    void storeName (Slot& s, const std::string& utf8)
    {
        // Odd while written, from whatever it was: a write cut short (a crash) cannot leave it stuck.
        const auto odd = s.nameSeq.load (std::memory_order_relaxed) | 1u;
        s.nameSeq.store (odd, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);

        const auto length = std::min (utf8.size(), static_cast<size_t> (nameBytes - 1));
        for (size_t i = 0; i < static_cast<size_t> (nameBytes); ++i)
            std::atomic_ref<char> (s.name[i]).store (i < length ? utf8[i] : '\0', std::memory_order_relaxed);

        s.nameSeq.store (odd + 1, std::memory_order_release);
    }
}

TapEndpoint::TapEndpoint()
{
    auto* seg = segment();
    if (seg == nullptr)
        return;

    const auto me = currentProcessId();
    const auto claiming = packClaim (SlotState::claiming, me);

    for (auto& s : seg->slots)
    {
        // Free, or left (active or half-claimed) by a process that is gone. The compare covers the
        // owner too, so two Taps reclaiming the same dead slot cannot both win.
        auto seen = s.claim.load (std::memory_order_acquire);
        const auto takeable = stateOf (seen) == SlotState::free
                           || ! ownerIsAlive (ownerOf (seen), s.ownerStart.load (std::memory_order_relaxed));
        if (! takeable || ! s.claim.compare_exchange_strong (seen, claiming, std::memory_order_acq_rel))
            continue;

        if (! reserveSlot (s))
        {
            s.claim.store (packClaim (SlotState::free, 0), std::memory_order_release);
            return;
        }

        epoch = nextEpoch (s.epoch.load (std::memory_order_relaxed));
        s.epoch.store (epoch, std::memory_order_relaxed);
        s.ownerStart.store (processStartTime (me), std::memory_order_relaxed);
        s.linkId.store (0, std::memory_order_relaxed);
        s.rateBits.store (0, std::memory_order_relaxed);
        s.freeHead.store (0, std::memory_order_relaxed);
        s.lastWriteNs.store (0, std::memory_order_relaxed);
        s.lastReadNs.store (0, std::memory_order_relaxed);
        s.delayRequest.store (0, std::memory_order_relaxed);
        storeName (s, {});
        s.claim.store (packClaim (SlotState::active, me), std::memory_order_release);
        slot = &s;
        return;
    }
}

TapEndpoint::~TapEndpoint()
{
    if (slot == nullptr)
        return;

    slot->linkId.store (0, std::memory_order_relaxed);
    slot->epoch.store (nextEpoch (epoch), std::memory_order_release);
    slot->claim.store (packClaim (SlotState::free, 0), std::memory_order_release);
}

bool TapEndpoint::isTaken (std::uint64_t linkId, const Slot* except)
{
    if (auto* seg = segment())
        for (const auto& s : seg->slots)
            if (&s != except && s.linkId.load (std::memory_order_relaxed) == linkId && slotIsLive (s))
                return true;
    return false;
}

bool TapEndpoint::setLinkId (std::uint64_t linkId)
{
    if (slot == nullptr)
        return true;
    if (isTaken (linkId, slot))
        return false;
    slot->linkId.store (linkId, std::memory_order_release);
    return true;
}

void TapEndpoint::setName (const std::string& utf8)
{
    if (slot != nullptr)
        storeName (*slot, utf8);
}

void TapEndpoint::prepare (double sampleRate)
{
    if (slot == nullptr)
        return;

    epoch = nextEpoch (epoch);
    streamCount = 0;
    std::uint64_t bits;
    std::memcpy (&bits, &sampleRate, sizeof bits);
    slot->rateBits.store (bits, std::memory_order_relaxed);
    slot->freeHead.store (0, std::memory_order_relaxed);
    slot->epoch.store (epoch, std::memory_order_release);
}

void TapEndpoint::write (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> timelinePosition) noexcept
{
    if (slot == nullptr || numChannels < 1 || numSamples < 1)
        return;

    const auto* left = channels[0];
    const auto* right = numChannels > 1 ? channels[1] : channels[0];
    const auto clock = timelinePosition ? Clock::timeline : Clock::stream;
    const auto start = timelinePosition ? *timelinePosition : streamCount;
    ++generation;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto position = start + i;
        const auto index = ringIndex (position);
        auto& tag = slot->tags[index];

        // A per-frame seqlock: 0 while written, so a reader never takes a half-written frame.
        tag.store (0, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        std::atomic_ref<float> (slot->data[index][0]).store (left[i], std::memory_order_relaxed);
        std::atomic_ref<float> (slot->data[index][1]).store (right[i], std::memory_order_relaxed);
        tag.store (makeTag (epoch, clock, position, generation), std::memory_order_release);
    }

    if (! timelinePosition)
    {
        streamCount += numSamples;
        slot->freeHead.store (streamCount, std::memory_order_release);
    }

    slot->lastWriteNs.store (nowNs(), std::memory_order_relaxed);
}

bool TapEndpoint::isRead() const noexcept
{
    if (slot == nullptr)
        return false;
    const auto read = slot->lastReadNs.load (std::memory_order_relaxed);
    return read != 0 && nowNs() - read < readWindowNs;
}

int TapEndpoint::pollRequestedDelay() noexcept
{
    if (slot == nullptr)
        return 0;

    const auto request = slot->delayRequest.load (std::memory_order_relaxed);
    if (request != lastRequest)
    {
        lastRequest = request;
        pollsWithoutRequest = 0;
    }
    else if (pollsWithoutRequest < pollsBeforeLapse)
    {
        ++pollsWithoutRequest;
    }
    return pollsWithoutRequest < pollsBeforeLapse ? requestedDelay (request) : 0;
}

std::optional<std::uint64_t> parseLinkId (const std::string& hex)
{
    if (hex.size() != 16)
        return std::nullopt;

    std::uint64_t value = 0;
    for (const auto c : hex)
    {
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else
            return std::nullopt;
        value = (value << 4) | static_cast<std::uint64_t> (digit);
    }
    return value;
}

std::string formatLinkId (std::uint64_t id)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out (16, '0');
    for (int i = 15; i >= 0; --i, id >>= 4)
        out[(size_t) i] = digits[id & 0xf];
    return out;
}

} // namespace calcite::link
