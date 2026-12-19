#pragma once

#include <array>
#include <cstdint>

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define AGATE_LANES_SSE2 1
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define AGATE_LANES_NEON 1
#endif

// Four float lanes and four int32 lanes, the operations the kernels need. Every implementation does
// the same IEEE single operations in the same order (no fused multiply-add; the horizontal sum is
// (0 + 1) + (2 + 3)), so ScalarLanes and NativeLanes give the same bits: the kernels' tests compare
// them, which is how a platform's SIMD is held to the reference (NOTES.md, M1 test plan, [kernels]).

namespace agate::player::lanes
{

struct ScalarLanes
{
    struct F { std::array<float, 4> v; };
    struct I { std::array<std::int32_t, 4> v; };

    static F load (const float* p) noexcept { return { { p[0], p[1], p[2], p[3] } }; }
    static F loadReversed (const float* p) noexcept { return { { p[3], p[2], p[1], p[0] } }; }
    static F splat (float x) noexcept { return { { x, x, x, x } }; }
    static F zero() noexcept { return splat (0.0f); }
    static F set (float a, float b, float c, float d) noexcept { return { { a, b, c, d } }; }
    static F add (F a, F b) noexcept { return { { a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3] } }; }
    static F mul (F a, F b) noexcept { return { { a.v[0] * b.v[0], a.v[1] * b.v[1], a.v[2] * b.v[2], a.v[3] * b.v[3] } }; }
    static float sum (F a) noexcept { return (a.v[0] + a.v[1]) + (a.v[2] + a.v[3]); }

    /** sum (a) into out[0] and sum (b) into out[1]. */
    static void sum2 (F a, F b, float* out) noexcept
    {
        out[0] = sum (a);
        out[1] = sum (b);
    }

    static I splatI (std::int32_t x) noexcept { return { { x, x, x, x } }; }
    static I ramp (std::int32_t x) noexcept { return { { 0, x, 2 * x, 3 * x } }; }
    static I addI (I a, I b) noexcept { return { { a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3] } }; }

    /** The (value, difference) pairs at tab[2 · idx[j]], as two vectors. */
    static void pairs (const float* tab, const std::array<std::int32_t, 4>& idx, F& v, F& d) noexcept
    {
        for (size_t j = 0; j < 4; ++j)
        {
            v.v[j] = tab[2 * idx[j]];
            d.v[j] = tab[2 * idx[j] + 1];
        }
    }

    /** (u >> bits) into idx, (float) (u & (2^bits − 1)) · 2^−bits as the fraction. */
    static F split (I u, int bits, std::array<std::int32_t, 4>& idx) noexcept
    {
        const auto mask = (1 << bits) - 1;
        const auto scale = 1.0f / (float) (1 << bits);
        F t {};
        for (size_t j = 0; j < 4; ++j)
        {
            idx[j] = u.v[j] >> bits;
            t.v[j] = (float) (u.v[j] & mask) * scale;
        }
        return t;
    }
};

#if AGATE_LANES_SSE2
struct NativeLanes
{
    struct F { __m128 v; };
    struct I { __m128i v; };

    static F load (const float* p) noexcept { return { _mm_loadu_ps (p) }; }
    static F loadReversed (const float* p) noexcept
    {
        const auto a = _mm_loadu_ps (p);
        return { _mm_shuffle_ps (a, a, _MM_SHUFFLE (0, 1, 2, 3)) };
    }
    static F splat (float x) noexcept { return { _mm_set1_ps (x) }; }
    static F zero() noexcept { return { _mm_setzero_ps() }; }
    static F set (float a, float b, float c, float d) noexcept { return { _mm_set_ps (d, c, b, a) }; }
    static F add (F a, F b) noexcept { return { _mm_add_ps (a.v, b.v) }; }
    static F mul (F a, F b) noexcept { return { _mm_mul_ps (a.v, b.v) }; }
    static float sum (F a) noexcept
    {
        alignas (16) float v[4];
        _mm_store_ps (v, a.v);
        return (v[0] + v[1]) + (v[2] + v[3]);
    }

    // Both sums in two pairwise steps of shuffles, the same additions as sum (addition commutes exactly).
    static void sum2 (F a, F b, float* out) noexcept
    {
        const auto pairs = _mm_add_ps (_mm_shuffle_ps (a.v, b.v, _MM_SHUFFLE (2, 0, 2, 0)), _mm_shuffle_ps (a.v, b.v, _MM_SHUFFLE (3, 1, 3, 1)));
        const auto sums = _mm_add_ps (_mm_shuffle_ps (pairs, pairs, _MM_SHUFFLE (2, 0, 2, 0)), _mm_shuffle_ps (pairs, pairs, _MM_SHUFFLE (3, 1, 3, 1)));
        _mm_storel_pi ((__m64*) out, sums);
    }

    static I splatI (std::int32_t x) noexcept { return { _mm_set1_epi32 (x) }; }
    static I ramp (std::int32_t x) noexcept { return { _mm_set_epi32 (3 * x, 2 * x, x, 0) }; }
    static I addI (I a, I b) noexcept { return { _mm_add_epi32 (a.v, b.v) }; }

    static void pairs (const float* tab, const std::array<std::int32_t, 4>& idx, F& v, F& d) noexcept
    {
        const auto p01 = _mm_loadh_pi (_mm_loadl_pi (_mm_setzero_ps(), (const __m64*) (tab + 2 * idx[0])), (const __m64*) (tab + 2 * idx[1]));
        const auto p23 = _mm_loadh_pi (_mm_loadl_pi (_mm_setzero_ps(), (const __m64*) (tab + 2 * idx[2])), (const __m64*) (tab + 2 * idx[3]));
        v.v = _mm_shuffle_ps (p01, p23, _MM_SHUFFLE (2, 0, 2, 0));
        d.v = _mm_shuffle_ps (p01, p23, _MM_SHUFFLE (3, 1, 3, 1));
    }

    static F split (I u, int bits, std::array<std::int32_t, 4>& idx) noexcept
    {
        _mm_storeu_si128 ((__m128i*) idx.data(), _mm_srli_epi32 (u.v, bits));
        const auto frac = _mm_and_si128 (u.v, _mm_set1_epi32 ((1 << bits) - 1));
        return { _mm_mul_ps (_mm_cvtepi32_ps (frac), _mm_set1_ps (1.0f / (float) (1 << bits))) };
    }
};
#elif AGATE_LANES_NEON
struct NativeLanes
{
    struct F { float32x4_t v; };
    struct I { int32x4_t v; };

    static F load (const float* p) noexcept { return { vld1q_f32 (p) }; }
    static F loadReversed (const float* p) noexcept
    {
        const auto a = vrev64q_f32 (vld1q_f32 (p));
        return { vcombine_f32 (vget_high_f32 (a), vget_low_f32 (a)) };
    }
    static F splat (float x) noexcept { return { vdupq_n_f32 (x) }; }
    static F zero() noexcept { return splat (0.0f); }
    static F set (float a, float b, float c, float d) noexcept
    {
        const float v[4] { a, b, c, d };
        return { vld1q_f32 (v) };
    }
    static F add (F a, F b) noexcept { return { vaddq_f32 (a.v, b.v) }; }
    static F mul (F a, F b) noexcept { return { vmulq_f32 (a.v, b.v) }; }
    static float sum (F a) noexcept
    {
        float v[4];
        vst1q_f32 (v, a.v);
        return (v[0] + v[1]) + (v[2] + v[3]);
    }

    static void sum2 (F a, F b, float* out) noexcept
    {
       #if defined (__aarch64__) || defined (_M_ARM64)
        const auto pairs = vpaddq_f32 (a.v, b.v);
        vst1_f32 (out, vget_low_f32 (vpaddq_f32 (pairs, pairs)));
       #else
        out[0] = sum (a);
        out[1] = sum (b);
       #endif
    }

    static I splatI (std::int32_t x) noexcept { return { vdupq_n_s32 (x) }; }
    static I ramp (std::int32_t x) noexcept
    {
        const std::int32_t v[4] { 0, x, 2 * x, 3 * x };
        return { vld1q_s32 (v) };
    }
    static I addI (I a, I b) noexcept { return { vaddq_s32 (a.v, b.v) }; }

    static void pairs (const float* tab, const std::array<std::int32_t, 4>& idx, F& v, F& d) noexcept
    {
        const auto p01 = vcombine_f32 (vld1_f32 (tab + 2 * idx[0]), vld1_f32 (tab + 2 * idx[1]));
        const auto p23 = vcombine_f32 (vld1_f32 (tab + 2 * idx[2]), vld1_f32 (tab + 2 * idx[3]));
        const auto split = vuzpq_f32 (p01, p23);
        v.v = split.val[0];
        d.v = split.val[1];
    }

    static F split (I u, int bits, std::array<std::int32_t, 4>& idx) noexcept
    {
        vst1q_s32 (idx.data(), vshlq_s32 (u.v, vdupq_n_s32 (-bits)));
        const auto frac = vandq_s32 (u.v, vdupq_n_s32 ((1 << bits) - 1));
        return { vmulq_f32 (vcvtq_f32_s32 (frac), vdupq_n_f32 (1.0f / (float) (1 << bits))) };
    }
};
#else
using NativeLanes = ScalarLanes;
#endif

} // namespace agate::player::lanes
