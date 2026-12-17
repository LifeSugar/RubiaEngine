#pragma once

#include "math/MathCommon.hpp"

#include <cmath>
#include <cstddef>
#include <type_traits>

namespace rubia::math
{

struct Vec2
{
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() noexcept = default;
    constexpr explicit Vec2(float scalar) noexcept
        : x(scalar)
        , y(scalar)
    {
    }
    constexpr Vec2(float inX, float inY) noexcept
        : x(inX)
        , y(inY)
    {
    }

    [[nodiscard]] static constexpr std::size_t length() noexcept { return 2; }

    [[nodiscard]] constexpr float& operator[](std::size_t index) noexcept
    {
        return index == 0 ? x : y;
    }

    [[nodiscard]] constexpr const float& operator[](std::size_t index) const noexcept
    {
        return index == 0 ? x : y;
    }

    [[nodiscard]] constexpr float* data() noexcept { return &x; }
    [[nodiscard]] constexpr const float* data() const noexcept { return &x; }

    [[nodiscard]] constexpr Vec2 operator+() const noexcept { return *this; }
    [[nodiscard]] constexpr Vec2 operator-() const noexcept { return { -x, -y }; }

    constexpr Vec2& operator+=(const Vec2& rhs) noexcept
    {
        x += rhs.x;
        y += rhs.y;
        return *this;
    }

    constexpr Vec2& operator-=(const Vec2& rhs) noexcept
    {
        x -= rhs.x;
        y -= rhs.y;
        return *this;
    }

    constexpr Vec2& operator*=(float scalar) noexcept
    {
        x *= scalar;
        y *= scalar;
        return *this;
    }

    constexpr Vec2& operator*=(const Vec2& rhs) noexcept
    {
        x *= rhs.x;
        y *= rhs.y;
        return *this;
    }

    constexpr Vec2& operator/=(float scalar) noexcept
    {
        const float inv = 1.0f / scalar;
        x *= inv;
        y *= inv;
        return *this;
    }

    constexpr Vec2& operator/=(const Vec2& rhs) noexcept
    {
        x /= rhs.x;
        y /= rhs.y;
        return *this;
    }
};

static_assert(sizeof(Vec2) == 8);
static_assert(alignof(Vec2) == 4);
static_assert(std::is_trivially_copyable_v<Vec2>);
static_assert(std::is_standard_layout_v<Vec2>);

[[nodiscard]] constexpr bool operator==(const Vec2& a, const Vec2& b) noexcept
{
    return a.x == b.x && a.y == b.y;
}

[[nodiscard]] constexpr bool operator!=(const Vec2& a, const Vec2& b) noexcept
{
    return !(a == b);
}

[[nodiscard]] constexpr Vec2 operator+(const Vec2& a, const Vec2& b) noexcept
{
    return { a.x + b.x, a.y + b.y };
}

[[nodiscard]] constexpr Vec2 operator-(const Vec2& a, const Vec2& b) noexcept
{
    return { a.x - b.x, a.y - b.y };
}

[[nodiscard]] constexpr Vec2 operator*(const Vec2& v, float s) noexcept
{
    return { v.x * s, v.y * s };
}

[[nodiscard]] constexpr Vec2 operator*(float s, const Vec2& v) noexcept
{
    return { s * v.x, s * v.y };
}

[[nodiscard]] constexpr Vec2 operator*(const Vec2& a, const Vec2& b) noexcept
{
    return { a.x * b.x, a.y * b.y };
}

[[nodiscard]] constexpr Vec2 operator/(const Vec2& v, float s) noexcept
{
    const float inv = 1.0f / s;
    return { v.x * inv, v.y * inv };
}

[[nodiscard]] constexpr Vec2 operator/(const Vec2& a, const Vec2& b) noexcept
{
    return { a.x / b.x, a.y / b.y };
}

[[nodiscard]] constexpr float dot(const Vec2& a, const Vec2& b) noexcept
{
    return a.x * b.x + a.y * b.y;
}

[[nodiscard]] constexpr float lengthSquared(const Vec2& v) noexcept
{
    return dot(v, v);
}

[[nodiscard]] inline float length(const Vec2& v) noexcept
{
    return std::sqrt(lengthSquared(v));
}

[[nodiscard]] inline Vec2 normalize(const Vec2& v) noexcept
{
    const float lenSq = lengthSquared(v);
    if (lenSq <= 0.0f)
    {
        return {};
    }
    return v * (1.0f / std::sqrt(lenSq));
}

[[nodiscard]] inline Vec2 abs(const Vec2& v) noexcept
{
    return { std::fabs(v.x), std::fabs(v.y) };
}

[[nodiscard]] constexpr Vec2 min(const Vec2& a, const Vec2& b) noexcept
{
    return { min(a.x, b.x), min(a.y, b.y) };
}

[[nodiscard]] constexpr Vec2 max(const Vec2& a, const Vec2& b) noexcept
{
    return { max(a.x, b.x), max(a.y, b.y) };
}

} // namespace rubia::math
