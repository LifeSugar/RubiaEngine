#pragma once

#include "math/MathCommon.hpp"
#include "math/Vec2.hpp"

#include <cmath>
#include <cstddef>
#include <type_traits>

namespace rubia::math
{

struct Vec4;

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() noexcept = default;
    constexpr explicit Vec3(float scalar) noexcept
        : x(scalar)
        , y(scalar)
        , z(scalar)
    {
    }
    constexpr Vec3(float inX, float inY, float inZ) noexcept
        : x(inX)
        , y(inY)
        , z(inZ)
    {
    }
    constexpr Vec3(const Vec2& xy, float inZ) noexcept
        : x(xy.x)
        , y(xy.y)
        , z(inZ)
    {
    }
    constexpr explicit Vec3(const Vec4& v) noexcept;

    [[nodiscard]] static constexpr std::size_t length() noexcept { return 3; }

    [[nodiscard]] constexpr float& operator[](std::size_t index) noexcept
    {
        return index == 0 ? x : (index == 1 ? y : z);
    }

    [[nodiscard]] constexpr const float& operator[](std::size_t index) const noexcept
    {
        return index == 0 ? x : (index == 1 ? y : z);
    }

    [[nodiscard]] constexpr float* data() noexcept { return &x; }
    [[nodiscard]] constexpr const float* data() const noexcept { return &x; }

    [[nodiscard]] constexpr Vec3 operator+() const noexcept { return *this; }
    [[nodiscard]] constexpr Vec3 operator-() const noexcept { return { -x, -y, -z }; }

    constexpr Vec3& operator+=(const Vec3& rhs) noexcept
    {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        return *this;
    }

    constexpr Vec3& operator-=(const Vec3& rhs) noexcept
    {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        return *this;
    }

    constexpr Vec3& operator*=(float scalar) noexcept
    {
        x *= scalar;
        y *= scalar;
        z *= scalar;
        return *this;
    }

    constexpr Vec3& operator*=(const Vec3& rhs) noexcept
    {
        x *= rhs.x;
        y *= rhs.y;
        z *= rhs.z;
        return *this;
    }

    constexpr Vec3& operator/=(float scalar) noexcept
    {
        const float inv = 1.0f / scalar;
        x *= inv;
        y *= inv;
        z *= inv;
        return *this;
    }

    constexpr Vec3& operator/=(const Vec3& rhs) noexcept
    {
        x /= rhs.x;
        y /= rhs.y;
        z /= rhs.z;
        return *this;
    }
};

static_assert(sizeof(Vec3) == 12);
static_assert(alignof(Vec3) == 4);
static_assert(std::is_trivially_copyable_v<Vec3>);
static_assert(std::is_standard_layout_v<Vec3>);

[[nodiscard]] constexpr bool operator==(const Vec3& a, const Vec3& b) noexcept
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

[[nodiscard]] constexpr bool operator!=(const Vec3& a, const Vec3& b) noexcept
{
    return !(a == b);
}

[[nodiscard]] constexpr Vec3 operator+(const Vec3& a, const Vec3& b) noexcept
{
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

[[nodiscard]] constexpr Vec3 operator-(const Vec3& a, const Vec3& b) noexcept
{
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

[[nodiscard]] constexpr Vec3 operator*(const Vec3& v, float s) noexcept
{
    return { v.x * s, v.y * s, v.z * s };
}

[[nodiscard]] constexpr Vec3 operator*(float s, const Vec3& v) noexcept
{
    return { s * v.x, s * v.y, s * v.z };
}

[[nodiscard]] constexpr Vec3 operator*(const Vec3& a, const Vec3& b) noexcept
{
    return { a.x * b.x, a.y * b.y, a.z * b.z };
}

[[nodiscard]] constexpr Vec3 operator/(const Vec3& v, float s) noexcept
{
    const float inv = 1.0f / s;
    return { v.x * inv, v.y * inv, v.z * inv };
}

[[nodiscard]] constexpr Vec3 operator/(const Vec3& a, const Vec3& b) noexcept
{
    return { a.x / b.x, a.y / b.y, a.z / b.z };
}

[[nodiscard]] constexpr float dot(const Vec3& a, const Vec3& b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] constexpr Vec3 cross(const Vec3& a, const Vec3& b) noexcept
{
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

[[nodiscard]] constexpr float lengthSquared(const Vec3& v) noexcept
{
    return dot(v, v);
}

[[nodiscard]] inline float length(const Vec3& v) noexcept
{
    return std::sqrt(lengthSquared(v));
}

[[nodiscard]] inline Vec3 normalize(const Vec3& v) noexcept
{
    const float lenSq = lengthSquared(v);
    if (lenSq <= 0.0f)
    {
        return {};
    }
    return v * (1.0f / std::sqrt(lenSq));
}

[[nodiscard]] inline Vec3 abs(const Vec3& v) noexcept
{
    return { std::fabs(v.x), std::fabs(v.y), std::fabs(v.z) };
}

[[nodiscard]] constexpr Vec3 min(const Vec3& a, const Vec3& b) noexcept
{
    return { min(a.x, b.x), min(a.y, b.y), min(a.z, b.z) };
}

[[nodiscard]] constexpr Vec3 max(const Vec3& a, const Vec3& b) noexcept
{
    return { max(a.x, b.x), max(a.y, b.y), max(a.z, b.z) };
}

[[nodiscard]] constexpr Vec3 radians(const Vec3& degreesVec) noexcept
{
    return { radians(degreesVec.x), radians(degreesVec.y), radians(degreesVec.z) };
}

[[nodiscard]] constexpr Vec3 degrees(const Vec3& radiansVec) noexcept
{
    return { degrees(radiansVec.x), degrees(radiansVec.y), degrees(radiansVec.z) };
}

} // namespace rubia::math
