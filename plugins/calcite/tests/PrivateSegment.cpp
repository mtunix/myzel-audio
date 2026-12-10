// Every test process maps a segment of its own: ctest runs test cases as parallel processes, which
// would otherwise see each other's Taps in the user's segment.

#include "dsp/link/Segment.h"

#include <string>

namespace
{
    struct PrivateSegment
    {
        PrivateSegment()
        {
            calcite::link::setSegmentNameOverride (name);
        }

        ~PrivateSegment()
        {
            calcite::link::unlinkSegment (name);
        }

#if defined(_WIN32)
        std::string name = "Local\\MyzelCalciteTest-" + std::to_string (calcite::link::currentProcessId());
#else
        std::string name = "/calcite-test-" + std::to_string (calcite::link::currentProcessId());
#endif
    };

    const PrivateSegment privateSegment;
}
