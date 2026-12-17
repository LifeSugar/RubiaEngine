#pragma once

#include "math/MathCommon.hpp"
#include "math/Quat.hpp"
#include "math/Vec3.hpp"

#include <cstddef>
#include <type_traits>

namespace rubia::math
{

struct Mat4;

/// Column-major 3x3 matrix (columns[col][row]).
struct Mat3
{
    Vec3 columns[3];

    constexpr Mat3() noexcept
        : columns{ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }
    {
    }

    constexpr explicit Mat3(float diagonal) noexcept
        : columns{ { diagonal, 0.0f, 0.0f }, { 0.0f, diagonal, 0.0f }, { 0.0f, 0.0f, diagonal } }
    {
    }

    constexpr Mat3(const Vec3& c0, const Vec3& c1, const Vec3& c2) noexcept
        : columns{ c0, c1, c2 }
    {
    }

    constexpr explicit Mat3(const Mat4& m) noexcept;

    [[nodiscard]] static constexpr Mat3 identity() noexcept
    {
        return Mat3(1.0f);
    }

    [[nodiscard]] static constexpr Mat3 fromQuat(const Quat& q) noexcept
    {
        const float xx = q.x * q.x;
        const float yy = q.y * q.y;
        const float zz = q.z * q.z;
        const float xz = q.x * q.z;
        const float xy = q.x * q.y;
        const float yz = q.y * q.z;
        const float wx = q.w * q.x;
        const float wy = q.w * q.y;
        const float wz = q.w * q.z;

        return {
            { 1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy) },
            { 2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx) },
            { 2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy) }
        };
    }

    [[nodiscard]] constexpr Vec3& operator[](std::size_t col) noexcept
    {
        return columns[col];
    }

    [[nodiscard]] constexpr const Vec3& operator[](std::size_t col) const noexcept
    {
        return columns[col];
    }

    [[nodiscard]] constexpr float* data() noexcept { return &columns[0].x; }
    [[nodiscard]] constexpr const float* data() const noexcept { return &columns[0].x; }
};

static_assert(sizeof(Mat3) == 36);
static_assert(alignof(Mat3) == 4);
static_assert(std::is_trivially_copyable_v<Mat3>);
static_assert(std::is_standard_layout_v<Mat3>);

[[nodiscard]] constexpr bool operator==(const Mat3& a, const Mat3& b) noexcept
{
    return a.columns[0] == b.columns[0] &&
        a.columns[1] == b.columns[1] &&
        a.columns[2] == b.columns[2];
}

[[nodiscard]] constexpr bool operator!=(const Mat3& a, const Mat3& b) noexcept
{
    return !(a == b);
}

[[nodiscard]] constexpr Vec3 operator*(const Mat3& m, const Vec3& v) noexcept
{
    return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z;
}

[[nodiscard]] constexpr Mat3 operator*(const Mat3& a, const Mat3& b) noexcept
{
    return {
        a * b.columns[0],
        a * b.columns[1],
        a * b.columns[2]
    };
}

[[nodiscard]] constexpr Mat3 transpose(const Mat3& m) noexcept
{
    return {
        { m[0].x, m[1].x, m[2].x },
        { m[0].y, m[1].y, m[2].y },
        { m[0].z, m[1].z, m[2].z }
    };
}

[[nodiscard]] constexpr float determinant(const Mat3& m) noexcept
{
    return dot(m.columns[0], cross(m.columns[1], m.columns[2]));
}

[[nodiscard]] inline Mat3 inverse(const Mat3& m) noexcept
{
    const Vec3 c0 = cross(m.columns[1], m.columns[2]);
    const Vec3 c1 = cross(m.columns[2], m.columns[0]);
    const Vec3 c2 = cross(m.columns[0], m.columns[1]);
    const float det = dot(m.columns[0], c0);
    if (std::fabs(det) <= 1.0e-12f)
    {
        return Mat3(0.0f);
    }
    const float invDet = 1.0f / det;
    return transpose(Mat3(c0 * invDet, c1 * invDet, c2 * invDet));
}

} // namespace rubia::math
