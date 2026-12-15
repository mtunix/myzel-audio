#pragma once

#include "support/Analysis.h"

#include "common/testing/GateChecks.h"

#include <string>
#include <vector>

/**
    Golden renders: a stereo render stored as interleaved float32 under tests/<path>. A refactor
    that changes the sound fails; after an intended sound change, re-record with
    INKCAP_UPDATE_GOLDEN=1 (and say so in the commit).
*/
namespace inkcap::testing
{

/** The kit's golden check on a render, interleaved (a mono render on both channels); the gate is error energy, since libms round differently. */
inline void checkGolden (const std::string& relativePath, const analysis::Stereo& out, double gateDb = -90.0)
{
    std::vector<float> interleaved (2 * out.size());
    for (size_t i = 0; i < out.size(); ++i)
    {
        interleaved[2 * i] = out.left[i];
        interleaved[2 * i + 1] = out.right.empty() ? out.left[i] : out.right[i];
    }
    myzel::testing::gates::checkGolden (interleaved, std::string (INKCAP_TEST_DATA_DIR) + "/" + relativePath, gateDb,
                                        myzel::testing::gates::goldenRecording ("INKCAP"));
}

} // namespace inkcap::testing
