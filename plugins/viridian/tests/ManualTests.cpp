#include "common/testing/ManualChecks.h"

#include <catch2/catch_test_macros.hpp>

// No docs/MANUAL.md until M5: the plugin builds with an empty manual.
TEST_CASE ("Manual: none yet, and every lookup is empty", "[manual]")
{
    myzel::testing::checkNoManual();
}
