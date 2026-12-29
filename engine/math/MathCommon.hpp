#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#if defined(_MSC_VER)
#define RUBIA_FORCEINLINE __forceinline
#define RUBIA_RESTRICT __restrict
#elif defined(__GNUC__) || defined(__clang__)
#define RUBIA_FORCEINLINE inline __attribute__((always_inline))
#define RUBIA_RESTRICT __restrict__
#else
#define RUBIA_FORCEINLINE inline
#define RUBIA_RESTRICT
#endif

namespace rubia::math
{

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;
inline constexpr float kHalfPi = 1.57079632679489661923f;
inline constexpr float kDegToRad = kPi / 180.0f;
inline constexpr float kRadToDeg = 180.0f / kPi;
inline constexpr float kEpsilon = 1.0e-6f;

[[nodiscard]] constexpr float radians(float degrees) noexcept
{
    return degrees * kDegToRad;
}

[[nodiscard]] constexpr float degrees(float radiansValue) noexcept
{
    return radiansValue * kRadToDeg;
}

[[nodiscard]] constexpr float clamp(float value, float minimum, float maximum) noexcept
{
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}

[[nodiscard]] constexpr float lerp(float a, float b, float t) noexcept
{
    return a + (b - a) * t;
}

[[nodiscard]] inline float abs(float value) noexcept
{
    return std::fabs(value);
}

[[nodiscard]] constexpr float min(float a, float b) noexcept
{
    return a < b ? a : b;
}

[[nodiscard]] constexpr float max(float a, float b) noexcept
{
    return a > b ? a : b;
}

[[nodiscard]] inline bool nearlyEqual(float a, float b, float epsilon = kEpsilon) noexcept
{
    return std::fabs(a - b) <= epsilon;
}

} // namespace rubia::math
