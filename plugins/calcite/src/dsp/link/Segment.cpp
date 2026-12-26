#include "dsp/link/Segment.h"

#include <cstddef>

namespace calcite::link
{

namespace
{
    std::string& nameOverride()
    {
        static std::string name;
        return name;
    }

    // Set once by mapAndCheck(), for reserveSlot().
    myzel::link::SharedMemory memory;

    std::size_t offsetOf (const Segment& seg, const Slot& slot)
    {
        return static_cast<std::size_t> (reinterpret_cast<const char*> (&slot) - reinterpret_cast<const char*> (&seg));
    }

    Segment* mapAndCheck()
    {
        memory = myzel::link::SharedMemory::map (segmentName(), sizeof (Segment));
        auto* mapped = static_cast<Segment*> (memory.data);
        if (mapped == nullptr)
            return nullptr;

        // The slots' headers are read by every listing: reserved now, so a full /dev/shm cannot fault there.
        for (const auto& slot : mapped->slots)
            if (! memory.reserve (offsetOf (*mapped, slot), offsetof (Slot, tags)))
                return nullptr;

        // A zero-filled segment is empty and valid; the magic only marks one written by this layout.
        auto expected = std::uint64_t { 0 };
        if (! mapped->magic.compare_exchange_strong (expected, segmentMagic) && expected != segmentMagic)
            return nullptr;
        return mapped;
    }
}

std::string segmentName()
{
    return nameOverride().empty() ? myzel::link::SharedMemory::nameFor ("calcite", layoutVersion) : nameOverride();
}

void setSegmentNameOverride (const std::string& name)
{
    nameOverride() = name;
}

void unlinkSegment (const std::string& name)
{
    myzel::link::SharedMemory::unlink (name);
}

Segment* segment()
{
    // Initialised once (Tap's and Switch's constructors come first); afterwards only a load.
    static Segment* const mapped = mapAndCheck();
    return mapped;
}

bool reserveSlot (const Slot& slot)
{
    const auto* seg = segment();
    return seg != nullptr && memory.reserve (offsetOf (*seg, slot), sizeof (Slot));
}

} // namespace calcite::link
