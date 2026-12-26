#pragma once

#include "common/testing/ScratchSession.h"

namespace spinel::tools
{

/** Checks the editor against the running plugin; the number of failures. */
int runUiSelfTest (const myzel::testing::ScratchSession&);

} // namespace spinel::tools
