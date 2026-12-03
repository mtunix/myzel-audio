#pragma once

// The realtime marker (NOTES.md, RealtimeSanitizer): [[clang::nonblocking]] where the build runs
// under RealtimeSanitizer (AGATE_RTSAN, Clang 20 or newer), nothing elsewhere.

#if defined(__has_feature)
 #if __has_feature(realtime_sanitizer)
  #define AGATE_NONBLOCKING [[clang::nonblocking]]
 #endif
#endif

#ifndef AGATE_NONBLOCKING
 #define AGATE_NONBLOCKING
#endif
