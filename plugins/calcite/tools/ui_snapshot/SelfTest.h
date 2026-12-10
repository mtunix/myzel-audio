#pragma once

#include "common/testing/ScratchSession.h"

namespace calcite::tools
{

/** The editors' self-test (src/ui/DESIGN.md, Snapshot tool and self-test): returns the failures. */
int runUiSelfTest (const myzel::testing::ScratchSession&);

}
