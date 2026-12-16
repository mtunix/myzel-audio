#include "common/manual/Manual.h"

// Linked straight into each plugin binary (cmake/MyzelPlugin.cmake). Volatile stores cannot be optimised away,
// so the manual, its map and the ref stay in the binary while no editor calls embedded() yet.
namespace
{
[[maybe_unused]] const bool kept = []
{
    const auto& e = myzel::manual::embedded();
    const void* volatile sink = e.markdown.data();
    sink = e.map.data();
    sink = e.ref.data();
    sink = e.repository.data();
    sink = e.plugin.data();
    return sink != nullptr;
}();
} // namespace
