// Every test process maps a segment of its own: ctest runs test cases as parallel processes, which
// would otherwise see each other's leads in the user's segment.

#include "common/link/SharedMemory.h"
#include "dsp/link/Endpoints.h"

namespace
{
    struct PrivateSegment
    {
        PrivateSegment() { spinel::link::setSegmentNameOverride (name); }
        ~PrivateSegment() { myzel::link::SharedMemory::unlink (name); }

#if defined(_WIN32)
        std::string name = "Local\\MyzelSpinelTest-" + std::to_string (myzel::link::currentProcessId());
#else
        std::string name = "/spinel-test-" + std::to_string (myzel::link::currentProcessId());
#endif
    };

    const PrivateSegment privateSegment;
}
