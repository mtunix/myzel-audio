#pragma once

// The Catch side of the gate kit (Gates.h, Signals.h): a plugin's GateTests check a gate's rows here,
// its golden tests their files.

#include "common/testing/Gates.h"
#include "common/testing/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace myzel::testing::gates
{

/** "group | item" of a row that may still fail. */
using Held = std::initializer_list<std::string_view>;

/**
    Every failing row as a failed check of its own (the first 40), then the verdict. A held row
    that fails is a warning instead; one that passes warns that it can be dropped.
*/
inline void checkRows (const std::vector<Row>& rows, Held held = {})
{
    REQUIRE_FALSE (rows.empty());
    auto shown = 0;
    auto ok = true;
    for (const auto& r : rows)
    {
        const auto label = r.group + " | " + r.item;
        const auto isHeld = std::find (held.begin(), held.end(), label) != held.end();
        if (r.verdict == Verdict::fail)
        {
            if (isHeld)
            {
                WARN ("held: " << describe (r));
                continue;
            }
            ok = false;
            if (shown++ < 40)
                FAIL_CHECK (describe (r));
        }
        else if (isHeld && r.verdict == Verdict::pass)
        {
            WARN ("passes now, drop it from the held rows: " << label);
        }
    }
    CHECK (ok);
}

/** compareGolden as a check: fails on a missing file, a wrong length or a reading over the limit, and warns what it recorded. */
inline GoldenResult checkGolden (std::span<const float> out, const std::string& path, double limit, bool record,
                                 GoldenScale scale = GoldenScale::goldenEnergy, std::span<const float> reference = {})
{
    auto r = compareGolden (out, path, limit, record, scale, reference);
    if (r.status == GoldenResult::Status::recorded)
    {
        WARN (r.message);
        return r;
    }
    INFO (r.message);
    CHECK (r.passed);
    return r;
}

} // namespace myzel::testing::gates
