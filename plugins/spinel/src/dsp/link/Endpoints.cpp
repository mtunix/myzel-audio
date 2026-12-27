#include "dsp/link/Endpoints.h"

#include "common/link/SharedMemory.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <random>

namespace spinel::link
{

using namespace myzel::link;

namespace
{
    std::string& nameOverride()
    {
        static std::string name;
        return name;
    }

    SharedMemory memory;

    std::uint64_t pack (SlotState state, std::uint64_t process) noexcept { return (process << 2) | static_cast<std::uint64_t> (state); }
    SlotState stateOf (std::uint64_t claim) noexcept { return static_cast<SlotState> (claim & 3u); }

    bool isLive (const Owner& o)
    {
        const auto claim = o.claim.load (std::memory_order_acquire);
        return stateOf (claim) == SlotState::active && ownerIsAlive (claim >> 2, o.start.load (std::memory_order_relaxed));
    }

    /** Takes a free slot, or one whose process is gone; the compare covers the owner, so two cannot both win. */
    bool claim (Owner& o)
    {
        auto seen = o.claim.load (std::memory_order_acquire);
        if (stateOf (seen) != SlotState::free && ownerIsAlive (seen >> 2, o.start.load (std::memory_order_relaxed)))
            return false;
        return o.claim.compare_exchange_strong (seen, pack (SlotState::claiming, currentProcessId()), std::memory_order_acq_rel);
    }

    void activate (Owner& o)
    {
        o.start.store (processStartTime (currentProcessId()), std::memory_order_relaxed);
        o.claim.store (pack (SlotState::active, currentProcessId()), std::memory_order_release);
    }

    void release (Owner& o) { o.claim.store (0, std::memory_order_release); }

    void storeName (Name& n, const std::string& utf8)
    {
        // Odd while written, from whatever it was: a write cut short (a crash) cannot leave it stuck.
        const auto odd = n.sequence.load (std::memory_order_relaxed) | 1u;
        n.sequence.store (odd, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        const auto length = std::min (utf8.size(), static_cast<std::size_t> (nameBytes - 1));
        for (std::size_t i = 0; i < static_cast<std::size_t> (nameBytes); ++i)
            std::atomic_ref<char> (n.text[i]).store (i < length ? utf8[i] : '\0', std::memory_order_relaxed);
        n.sequence.store (odd + 1, std::memory_order_release);
    }

    std::string loadName (const Name& n)
    {
        char copy[nameBytes];
        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const auto before = n.sequence.load (std::memory_order_acquire);
            for (int i = 0; i < nameBytes; ++i)
                copy[i] = std::atomic_ref<char> (const_cast<char&> (n.text[i])).load (std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_acquire);
            if ((before & 1u) == 0 && n.sequence.load (std::memory_order_relaxed) == before)
            {
                copy[nameBytes - 1] = '\0';
                return copy;
            }
        }
        return {};
    }

    std::uint32_t nextEpoch (std::uint32_t epoch) noexcept
    {
        ++epoch;
        return (epoch & Ring::epochMask) == 0 ? epoch + 1 : epoch;
    }

    std::size_t offsetIn (const Segment& seg, const void* part)
    {
        return static_cast<std::size_t> (static_cast<const char*> (part) - reinterpret_cast<const char*> (&seg));
    }

    Segment* mapAndCheck()
    {
        memory = SharedMemory::map (segmentName(), sizeof (Segment));
        auto* seg = static_cast<Segment*> (memory.data);
        if (seg == nullptr || ! memory.reserve (0, offsetof (Segment, leads)))
            return nullptr;
        for (const auto& lead : seg->leads)
            if (! memory.reserve (offsetIn (*seg, &lead), offsetof (LeadSlot, ring)))
                return nullptr;
        auto expected = std::uint64_t { 0 };
        if (! seg->magic.compare_exchange_strong (expected, segmentMagic) && expected != segmentMagic)
            return nullptr;
        return seg;
    }
}

std::string segmentName() { return nameOverride().empty() ? SharedMemory::nameFor ("spinel", layoutVersion) : nameOverride(); }
void setSegmentNameOverride (const std::string& name) { nameOverride() = name; }

Segment* segment()
{
    static Segment* const mapped = mapAndCheck();
    return mapped;
}

std::uint64_t makeLinkId()
{
    std::random_device device;
    std::uint64_t id = 0;
    while (id == 0)
        id = (static_cast<std::uint64_t> (device()) << 32) ^ device();
    return id;
}

std::string formatLinkId (std::uint64_t id)
{
    std::string out (16, '0');
    for (auto i = out.size(); i-- > 0; id >>= 4)
        out[i] = "0123456789abcdef"[id & 0xf];
    return out;
}

std::uint64_t parseLinkId (const std::string& hex)
{
    if (hex.size() != 16)
        return 0;
    std::uint64_t id = 0;
    for (const auto c : hex)
    {
        const auto digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0)
            return 0;
        id = (id << 4) | static_cast<std::uint64_t> (digit);
    }
    return id;
}

std::vector<LeadInfo> listLeads()
{
    std::vector<LeadInfo> leads;
    if (const auto* seg = segment())
        for (const auto& s : seg->leads)
            if (const auto id = s.linkId.load (std::memory_order_acquire); id != 0 && isLive (s.owner))
                leads.push_back ({ id, loadName (s.name), (s.owner.claim.load() >> 2) == currentProcessId() });
    return leads;
}

std::vector<DoubleInfo> listDoubles (std::uint64_t leadId)
{
    std::vector<DoubleInfo> doubles;
    if (const auto* seg = segment(); seg != nullptr && leadId != 0)
        for (const auto& s : seg->doubles)
        {
            const auto id = s.id.load (std::memory_order_acquire);
            if (id == 0 || s.leadId.load (std::memory_order_acquire) != leadId || ! isLive (s.owner))
                continue;
            DoubleInfo d;
            d.id = id;
            d.name = loadName (s.name);
            d.status = s.status.load (std::memory_order_relaxed);
            d.toCheck = static_cast<int> (s.toCheck.load (std::memory_order_relaxed));
            d.flags = s.flags.load (std::memory_order_relaxed);
            d.learned = Parts::unpack (s.learned.load (std::memory_order_relaxed));
            d.changed = Parts::unpack (s.changed.load (std::memory_order_relaxed));
            const auto answered = s.answered.load (std::memory_order_acquire);
            d.tightness = s.tightness.load (std::memory_order_relaxed);
            if (const auto asked = s.asked.load (std::memory_order_relaxed); asked != 0 && asked != answered)
                if (const auto r = TightnessRequest::unpack (asked); r.address == TightnessRequest::addressFor (id, leadId))
                    d.tightness = r.percent;
            // The slot may have changed hands meanwhile.
            std::atomic_thread_fence (std::memory_order_acquire);
            if (s.id.load (std::memory_order_relaxed) == id)
                doubles.push_back (std::move (d));
        }
    return doubles;
}

LeadEndpoint::LeadEndpoint()
{
    auto* seg = segment();
    if (seg == nullptr)
        return;
    for (auto& s : seg->leads)
        if (claim (s.owner))
        {
            if (! memory.reserve (offsetIn (*seg, &s), sizeof (LeadSlot)))
            {
                release (s.owner);
                return;
            }
            epoch = nextEpoch (s.epoch.load (std::memory_order_relaxed));
            s.epoch.store (epoch, std::memory_order_relaxed);
            s.linkId.store (0, std::memory_order_relaxed);
            s.rateBits.store (0, std::memory_order_relaxed);
            s.lastWriteNs.store (0, std::memory_order_relaxed);
            s.learnWanted.store (0, std::memory_order_relaxed);
            s.bypassed.store (0, std::memory_order_relaxed);
            s.handOver.store (0, std::memory_order_relaxed);
            storeName (s.name, {});
            activate (s.owner);
            slot = &s;
            return;
        }
}

LeadEndpoint::~LeadEndpoint()
{
    if (slot == nullptr)
        return;
    slot->linkId.store (0, std::memory_order_relaxed);
    slot->epoch.store (nextEpoch (epoch), std::memory_order_release);
    release (slot->owner);
}

bool LeadEndpoint::setLinkId (std::uint64_t id)
{
    if (slot == nullptr)
        return true;
    for (const auto& s : segment()->leads)
        if (&s != slot && s.linkId.load (std::memory_order_relaxed) == id && isLive (s.owner))
            return false;
    slot->linkId.store (id, std::memory_order_release);
    return true;
}

void LeadEndpoint::setName (const std::string& utf8)
{
    if (slot != nullptr)
        storeName (slot->name, utf8);
}

void LeadEndpoint::prepare (double sampleRate)
{
    if (slot == nullptr)
        return;
    epoch = nextEpoch (epoch);
    slot->rateBits.store (std::bit_cast<std::uint64_t> (sampleRate), std::memory_order_relaxed);
    slot->epoch.store (epoch, std::memory_order_release);
}

void LeadEndpoint::write (const float* const* channels, int numChannels, int numSamples, std::int64_t position) noexcept
{
    if (slot == nullptr || numChannels < 1)
        return;
    const auto gain = 1.0f / static_cast<float> (numChannels);
    const auto now = nowNs();
    for (int i = 0; i < numSamples; ++i)
    {
        auto sum = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            sum += channels[c][i];
        slot->ring.write (epoch, Ring::tickFor (now), position + i, sum * gain);
    }
    slot->lastWriteNs.store (now, std::memory_order_release);
}

void LeadEndpoint::setBypassed (bool on) noexcept
{
    if (slot != nullptr)
        slot->bypassed.store (on ? 1 : 0, std::memory_order_relaxed);
}

namespace
{
    LeadSlot* liveLead (std::uint64_t linkId)
    {
        if (auto* seg = segment(); seg != nullptr && linkId != 0)
            for (auto& s : seg->leads)
                if (s.linkId.load (std::memory_order_acquire) == linkId && isLive (s.owner))
                    return &s;
        return nullptr;
    }
}

void setLeadBypassed (std::uint64_t linkId, bool on) noexcept
{
    if (auto* slot = liveLead (linkId))
        slot->bypassed.store (on ? 1 : 0, std::memory_order_relaxed);
}

bool takeHandOver (std::uint64_t linkId) noexcept
{
    auto* slot = liveLead (linkId);
    return slot != nullptr && slot->handOver.exchange (0, std::memory_order_acq_rel) != 0;
}

bool askToHandOver (std::uint64_t linkId, std::uint64_t word) noexcept
{
    auto* slot = liveLead (linkId);
    if (slot != nullptr)
        slot->handOver.store (word, std::memory_order_release);
    return slot != nullptr;
}

bool dropHandOver (std::uint64_t linkId, std::uint64_t word) noexcept
{
    auto* slot = liveLead (linkId);
    return slot != nullptr && slot->handOver.compare_exchange_strong (word, 0, std::memory_order_acq_rel);
}

void LeadEndpoint::askToLearn (bool start) noexcept
{
    if (slot == nullptr)
        return;
    slot->learnWanted.store (start ? 1 : 0, std::memory_order_relaxed);
    slot->learnCount.fetch_add (1, std::memory_order_release);
}

bool LeadEndpoint::askTightness (std::uint64_t doubleId, float percent, bool held) noexcept
{
    if (slot == nullptr || doubleId == 0)
        return false;
    const auto leadId = slot->linkId.load (std::memory_order_relaxed);
    for (auto& s : segment()->doubles)
        if (s.id.load (std::memory_order_acquire) == doubleId && s.leadId.load (std::memory_order_acquire) == leadId && isLive (s.owner))
        {
            // Should the slot change hands or the double its lead just now, the address keeps the request from being obeyed.
            const auto last = TightnessRequest::unpack (s.asked.load (std::memory_order_relaxed));
            s.asked.store (TightnessRequest { TightnessRequest::addressFor (doubleId, leadId), static_cast<std::uint16_t> (last.count + 1), held, percent }.pack(),
                           std::memory_order_release);
            return true;
        }
    return false;
}

DoubleEndpoint::DoubleEndpoint()
{
    if (auto* seg = segment())
        for (auto& s : seg->doubles)
            if (claim (s.owner))
            {
                s.id.store (0, std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_release);
                s.leadId.store (0, std::memory_order_relaxed);
                s.status.store (0, std::memory_order_relaxed);
                s.toCheck.store (0, std::memory_order_relaxed);
                s.flags.store (0, std::memory_order_relaxed);
                s.learned.store (0, std::memory_order_relaxed);
                s.changed.store (0, std::memory_order_relaxed);
                s.tightness.store (0.0f, std::memory_order_relaxed);
                s.asked.store (0, std::memory_order_relaxed);
                s.answered.store (0, std::memory_order_relaxed);
                storeName (s.name, {});
                s.id.store (id, std::memory_order_release);
                activate (s.owner);
                slot = &s;
                return;
            }
}

DoubleEndpoint::~DoubleEndpoint()
{
    if (slot == nullptr)
        return;
    slot->id.store (0, std::memory_order_relaxed);
    slot->leadId.store (0, std::memory_order_relaxed);
    release (slot->owner);
}

void DoubleEndpoint::setName (const std::string& utf8)
{
    if (slot != nullptr)
        storeName (slot->name, utf8);
}

void DoubleEndpoint::publish (const DoubleState& state) noexcept
{
    if (slot == nullptr)
        return;
    slot->status.store (state.status, std::memory_order_relaxed);
    slot->toCheck.store (static_cast<std::uint32_t> (state.toCheck), std::memory_order_relaxed);
    slot->flags.store (state.flags, std::memory_order_relaxed);
    slot->learned.store (state.learned, std::memory_order_relaxed);
    slot->changed.store (state.changed, std::memory_order_relaxed);
    slot->tightness.store (state.tightness, std::memory_order_relaxed);
    slot->answered.store (state.answered, std::memory_order_release);
    slot->leadId.store (state.leadId, std::memory_order_release);
}

std::uint64_t DoubleEndpoint::takeRequest() noexcept
{
    const auto asked = slot == nullptr ? 0 : slot->asked.load (std::memory_order_acquire);
    return asked == seen ? 0 : (seen = asked);
}

bool DoubleEndpoint::isAddressed (std::uint64_t request, std::uint64_t leadId) const noexcept
{
    return leadId != 0 && TightnessRequest::unpack (request).address == TightnessRequest::addressFor (id, leadId);
}

LeadView::LeadView (std::uint64_t linkId)
    : slot (liveLead (linkId)), epoch (slot == nullptr ? 0 : slot->epoch.load (std::memory_order_acquire))
{
}

double LeadView::sampleRate() const noexcept { return slot == nullptr ? 0.0 : std::bit_cast<double> (slot->rateBits.load (std::memory_order_relaxed)); }
std::int64_t LeadView::lastWriteNs() const noexcept { return slot == nullptr ? 0 : slot->lastWriteNs.load (std::memory_order_acquire); }
std::uint32_t LeadView::learnCount() const noexcept { return slot == nullptr ? 0 : slot->learnCount.load (std::memory_order_acquire); }
bool LeadView::learnWanted() const noexcept { return slot != nullptr && slot->learnWanted.load (std::memory_order_relaxed) != 0; }

int LeadView::read (std::int64_t position, float* out, int numSamples, std::optional<Ring::Tick> notBefore) const noexcept
{
    int n = 0;
    while (slot != nullptr && n < numSamples && slot->ring.read (epoch, position + n, out[n], notBefore))
        ++n;
    return n;
}

bool LeadView::has (std::int64_t position, std::optional<Ring::Tick> notBefore) const noexcept
{
    float unused;
    return slot != nullptr && slot->ring.read (epoch, position, unused, notBefore);
}

} // namespace spinel::link
