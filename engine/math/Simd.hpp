#pragma once

#include "math/MathCommon.hpp"

#if defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define RUBIA_MATH_SSE2 1
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#include <immintrin.h>
#include <xmmintrin.h>
#include <emmintrin.h>
#if defined(__FMA__) || defined(__AVX2__)
#define RUBIA_MATH_FMA 1
#else
#define RUBIA_MATH_FMA 0
#endif
#else
#define RUBIA_MATH_SSE2 0
#define RUBIA_MATH_FMA 0
#endif

#if !RUBIA_MATH_SSE2 && (defined(__ARM_NEON) || defined(__ARM_NEON__) || defined(_M_ARM64))
#define RUBIA_MATH_NEON 1
#include <arm_neon.h>
#else
#define RUBIA_MATH_NEON 0
#endif

namespace rubia::math::simd
{

RUBIA_FORCEINLINE void prefetch(const void* address) noexcept
{
#if RUBIA_MATH_SSE2
    _mm_prefetch(static_cast<const char*>(address), _MM_HINT_T0);
#elif defined(__GNUC__) || defined(__clang__)
    __builtin_prefetch(address, 0, 3);
#else
    (void)address;
#endif
}

#if RUBIA_MATH_SSE2

using Float4 = __m128;

[[nodiscard]] RUBIA_FORCEINLINE Float4 loadUnaligned(const float* ptr) noexcept
{
    return _mm_loadu_ps(ptr);
}

RUBIA_FORCEINLINE void storeUnaligned(float* ptr, Float4 v) noexcept
{
    _mm_storeu_ps(ptr, v);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 set(float x, float y, float z, float w) noexcept
{
    return _mm_set_ps(w, z, y, x);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 setAll(float s) noexcept
{
    return _mm_set1_ps(s);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 zero() noexcept
{
    return _mm_setzero_ps();
}

template <int Lane>
[[nodiscard]] RUBIA_FORCEINLINE Float4 splat(Float4 v) noexcept
{
    static_assert(Lane >= 0 && Lane < 4, "SIMD lane index out of range");
    return _mm_shuffle_ps(v, v, _MM_SHUFFLE(Lane, Lane, Lane, Lane));
}

template <int X, int Y, int Z, int W>
[[nodiscard]] RUBIA_FORCEINLINE Float4 swizzle(Float4 v) noexcept
{
    static_assert(X >= 0 && X < 4 && Y >= 0 && Y < 4 && Z >= 0 && Z < 4 && W >= 0 && W < 4);
    return _mm_shuffle_ps(v, v, _MM_SHUFFLE(W, Z, Y, X));
}

template <int X, int Y, int Z, int W>
[[nodiscard]] RUBIA_FORCEINLINE Float4 shuffle(Float4 a, Float4 b) noexcept
{
    static_assert(X >= 0 && X < 4 && Y >= 0 && Y < 4 && Z >= 0 && Z < 4 && W >= 0 && W < 4);
    return _mm_shuffle_ps(a, b, _MM_SHUFFLE(W, Z, Y, X));
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 add(Float4 a, Float4 b) noexcept
{
    return _mm_add_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 sub(Float4 a, Float4 b) noexcept
{
    return _mm_sub_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 mul(Float4 a, Float4 b) noexcept
{
    return _mm_mul_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 div(Float4 a, Float4 b) noexcept
{
    return _mm_div_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 mulAdd(Float4 a, Float4 b, Float4 c) noexcept
{
#if RUBIA_MATH_FMA
    return _mm_fmadd_ps(a, b, c);
#else
    return _mm_add_ps(_mm_mul_ps(a, b), c);
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 mulSub(Float4 a, Float4 b, Float4 c) noexcept
{
#if RUBIA_MATH_FMA
    return _mm_fmsub_ps(a, b, c);
#else
    return _mm_sub_ps(_mm_mul_ps(a, b), c);
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 unpackLo(Float4 a, Float4 b) noexcept
{
    return _mm_unpacklo_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 unpackHi(Float4 a, Float4 b) noexcept
{
    return _mm_unpackhi_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 moveLowHigh(Float4 a, Float4 b) noexcept
{
    return _mm_movelh_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 moveHighLow(Float4 a, Float4 b) noexcept
{
    return _mm_movehl_ps(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE float extract0(Float4 v) noexcept
{
    return _mm_cvtss_f32(v);
}

#elif RUBIA_MATH_NEON

using Float4 = float32x4_t;

[[nodiscard]] RUBIA_FORCEINLINE Float4 loadUnaligned(const float* ptr) noexcept
{
    return vld1q_f32(ptr);
}

RUBIA_FORCEINLINE void storeUnaligned(float* ptr, Float4 v) noexcept
{
    vst1q_f32(ptr, v);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 set(float x, float y, float z, float w) noexcept
{
    const float values[4] = { x, y, z, w };
    return vld1q_f32(values);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 setAll(float s) noexcept
{
    return vdupq_n_f32(s);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 zero() noexcept
{
    return vdupq_n_f32(0.0f);
}

template <int Lane>
[[nodiscard]] RUBIA_FORCEINLINE Float4 splat(Float4 v) noexcept
{
    static_assert(Lane >= 0 && Lane < 4, "SIMD lane index out of range");
#if defined(__aarch64__) || defined(_M_ARM64)
    return vdupq_laneq_f32(v, Lane);
#else
    return vdupq_n_f32(vgetq_lane_f32(v, Lane));
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 add(Float4 a, Float4 b) noexcept
{
    return vaddq_f32(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 sub(Float4 a, Float4 b) noexcept
{
    return vsubq_f32(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 mul(Float4 a, Float4 b) noexcept
{
    return vmulq_f32(a, b);
}

[[nodiscard]] RUBIA_FORCEINLINE Float4 mulAdd(Float4 a, Float4 b, Float4 c) noexcept
{
#if defined(__aarch64__) || defined(_M_ARM64)
    return vfmaq_f32(c, a, b);
#else
    return vmlaq_f32(c, a, b);
#endif
}

[[nodiscard]] RUBIA_FORCEINLINE float extract0(Float4 v) noexcept
{
    return vgetq_lane_f32(v, 0);
}

#endif

} // namespace rubia::math::simd
