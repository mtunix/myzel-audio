#pragma once

#include <cstddef>   // defines _MSVC_STL_VERSION under MSVC's library

namespace agate::testing
{

/**
    The allocation rows count every operator new, so a container's growth policy is in the figure: doubling
    (libstdc++, libc++) allocates up to 2 × its final size on the way, MSVC's 1.5 × growth up to 3 ×. The
    bounds were set on libstdc++ and scale by this (Settled 103).
*/
#if defined(_MSVC_STL_VERSION)
inline constexpr double libraryGrowth = 1.5;
#else
inline constexpr double libraryGrowth = 1.0;
#endif

} // namespace agate::testing
