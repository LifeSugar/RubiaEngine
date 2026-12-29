#pragma once

#include "math/MathCommon.hpp"
#include "math/Vec2.hpp"
#include "math/Vec3.hpp"

#include <cmath>
#include <cstddef>
#include <type_traits>

namespace rubia::math
{

struct Vec4
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    constexpr Vec4() noexcept = default;
    constexpr explicit Vec4(float scalar) noexcept
        : x(scalar)
        , y(scalar)
        , z(scalar)
        , w(scalar)
    {
    }
    constexpr Vec4(float inX, float inY, float inZ, float inW) noexcept
        : x(inX)
        , y(inY)
        , z(inZ)
        , w(inW)
    {
    }
    constexpr Vec4(const Vec3& xyz, float inW) noexcept
        : x(xyz.x)
        , y(xyz.y)
        , z(xyz.z)
        , w(inW)
    {
    }
    constexpr Vec4(const Vec2& xy, float inZ, float inW) noexcept
        : x(xy.x)
        , y(xy.y)
        , z(inZ)
        , w(inW)
    {
    }
    constexpr Vec4(const Vec2& xy, const Vec2& zw) noexcept
        : x(xy.x)
        , y(xy.y)
        , z(zw.x)
        , w(zw.y)
    {
    }

    [[nodiscard]] static constexpr std::size_t length() noexcept { return 4; }

    [[nodiscard]] constexpr float& operator[](std::size_t index) noexcept
    {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }

    [[nodiscard]] constexpr const float& operator[](std::size_t index) const noexcept
    {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }

    [[nodiscard]] constexpr float* data() noexcept { return &x; }
    [[nodiscard]] constexpr const float* data() const noexcept { return &x; }

    [[nodiscard]] constexpr Vec3 xyz() const noexcept { return { x, y, z }; }

    [[nodiscard]] constexpr Vec4 operator+() const noexcept { return *this; }
    [[nodiscard]] constexpr Vec4 operator-() const noexcept { return { -x, -y, -z, -w }; }

    constexpr Vec4& operator+=(const Vec4& rhs) noexcept
    {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        w += rhs.w;
        return *this;
    }

    constexpr Vec4& operator-=(const Vec4& rhs) noexcept
    {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        w -= rhs.w;
        return *this;
    }

    constexpr Vec4& operator*=(float scalar) noexcept
    {
        x *= scalar;
        y *= scalar;
        z *= scalar;
        w *= scalar;
        return *this;
    }

    constexpr Vec4& operator*=(const Vec4& rhs) noexcept
    {
        x *= rhs.x;
        y *= rhs.y;
        z *= rhs.z;
        w *= rhs.w;
        return *this;
    }

    constexpr Vec4& operator/=(float scalar) noexcept
    {
        const float inv = 1.0f / scalar;
        x *= inv;
        y *= inv;
        z *= inv;
        w *= inv;
        return *this;
    }

    constexpr Vec4& operator/=(const Vec4& rhs) noexcept
    {
        x /= rhs.x;
        y /= rhs.y;
        z /= rhs.z;
        w /= rhs.w;
        return *this;
    }
};

constexpr Vec3::Vec3(const Vec4& v) noexcept
    : x(v.x)
    , y(v.y)
    , z(v.z)
{
}

static_assert(sizeof(Vec4) == 16);
static_assert(alignof(Vec4) == 4);
static_assert(std::is_trivially_copyable_v<Vec4>);
static_assert(std::is_standard_layout_v<Vec4>);

[[nodiscard]] constexpr bool operator==(const Vec4& a, const Vec4& b) noexcept
{
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

[[nodiscard]] constexpr bool operator!=(const Vec4& a, const Vec4& b) noexcept
{
    return !(a == b);
}

[[nodiscard]] constexpr Vec4 operator+(const Vec4& a, const Vec4& b) noexcept
{
    return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w };
}

[[nodiscard]] constexpr Vec4 operator-(const Vec4& a, const Vec4& b) noexcept
{
    return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w };
}

[[nodiscard]] constexpr Vec4 operator*(const Vec4& v, float s) noexcept
{
    return { v.x * s, v.y * s, v.z * s, v.w * s };
}

[[nodiscard]] constexpr Vec4 operator*(float s, const Vec4& v) noexcept
{
    return { s * v.x, s * v.y, s * v.z, s * v.w };
}

[[nodiscard]] constexpr Vec4 operator*(const Vec4& a, const Vec4& b) noexcept
{
    return { a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w };
}

[[nodiscard]] constexpr Vec4 operator/(const Vec4& v, float s) noexcept
{
    const float inv = 1.0f / s;
    return { v.x * inv, v.y * inv, v.z * inv, v.w * inv };
}

[[nodiscard]] constexpr Vec4 operator/(const Vec4& a, const Vec4& b) noexcept
{
    return { a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w };
}

[[nodiscard]] constexpr float dot(const Vec4& a, const Vec4& b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

[[nodiscard]] constexpr float lengthSquared(const Vec4& v) noexcept
{
    return dot(v, v);
}

[[nodiscard]] inline float length(const Vec4& v) noexcept
{
    return std::sqrt(lengthSquared(v));
}

[[nodiscard]] inline Vec4 normalize(const Vec4& v) noexcept
{
    const float lenSq = lengthSquared(v);
    if (lenSq <= 0.0f)
    {
        return {};
    }
    return v * (1.0f / std::sqrt(lenSq));
}

[[nodiscard]] inline Vec4 abs(const Vec4& v) noexcept
{
    return { std::fabs(v.x), std::fabs(v.y), std::fabs(v.z), std::fabs(v.w) };
}

[[nodiscard]] constexpr Vec4 min(const Vec4& a, const Vec4& b) noexcept
{
    return { min(a.x, b.x), min(a.y, b.y), min(a.z, b.z), min(a.w, b.w) };
}

[[nodiscard]] constexpr Vec4 max(const Vec4& a, const Vec4& b) noexcept
{
    return { max(a.x, b.x), max(a.y, b.y), max(a.z, b.z), max(a.w, b.w) };
}

} // namespace rubia::math
