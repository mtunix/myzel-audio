#pragma once

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define AGATE_PAIR_SSE2 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define AGATE_PAIR_NEON 1
#endif

// Two doubles, one per channel, for the filters' recursions: each lane does the IEEE double
// operation the scalar code does, in the same order (no fused multiply-add), so a stereo voice
// renders the bits it rendered one channel at a time (NOTES.md, Cost).

namespace agate::voice
{

#if AGATE_PAIR_SSE2
struct Pair
{
    __m128d v;

    static Pair splat (double x) noexcept { return { _mm_set1_pd (x) }; }
    static Pair of (double left, double right) noexcept { return { _mm_set_pd (right, left) }; }
    double left() const noexcept { return _mm_cvtsd_f64 (v); }
    double right() const noexcept { return _mm_cvtsd_f64 (_mm_unpackhi_pd (v, v)); }
};

inline Pair operator+ (Pair a, Pair b) noexcept { return { _mm_add_pd (a.v, b.v) }; }
inline Pair operator- (Pair a, Pair b) noexcept { return { _mm_sub_pd (a.v, b.v) }; }
inline Pair operator* (Pair a, Pair b) noexcept { return { _mm_mul_pd (a.v, b.v) }; }
#elif AGATE_PAIR_NEON
struct Pair
{
    float64x2_t v;

    static Pair splat (double x) noexcept { return { vdupq_n_f64 (x) }; }
    static Pair of (double left, double right) noexcept { return { vsetq_lane_f64 (right, vdupq_n_f64 (left), 1) }; }
    double left() const noexcept { return vgetq_lane_f64 (v, 0); }
    double right() const noexcept { return vgetq_lane_f64 (v, 1); }
};

inline Pair operator+ (Pair a, Pair b) noexcept { return { vaddq_f64 (a.v, b.v) }; }
inline Pair operator- (Pair a, Pair b) noexcept { return { vsubq_f64 (a.v, b.v) }; }
inline Pair operator* (Pair a, Pair b) noexcept { return { vmulq_f64 (a.v, b.v) }; }
#else
struct Pair
{
    double l, r;

    static Pair splat (double x) noexcept { return { x, x }; }
    static Pair of (double left, double right) noexcept { return { left, right }; }
    double left() const noexcept { return l; }
    double right() const noexcept { return r; }
};

inline Pair operator+ (Pair a, Pair b) noexcept { return { a.l + b.l, a.r + b.r }; }
inline Pair operator- (Pair a, Pair b) noexcept { return { a.l - b.l, a.r - b.r }; }
inline Pair operator* (Pair a, Pair b) noexcept { return { a.l * b.l, a.r * b.r }; }
#endif

} // namespace agate::voice
