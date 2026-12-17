#pragma once

#include "math/MathCommon.hpp"
#include "math/Vec3.hpp"

#include <cmath>
#include <type_traits>

namespace rubia::math
{

struct Quat
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Quat() noexcept = default;
    constexpr Quat(float inW, float inX, float inY, float inZ) noexcept
        : x(inX)
        , y(inY)
        , z(inZ)
        , w(inW)
    {
    }

    [[nodiscard]] static constexpr Quat identity() noexcept
    {
        return { 1.0f, 0.0f, 0.0f, 0.0f };
    }

    /// Constructs a quaternion from XYZ Euler angles in radians (intrinsic ZYX / extrinsic XYZ: q = qz * qy * qx).
    [[nodiscard]] static inline Quat fromEuler(const Vec3& eulerRadians) noexcept
    {
        const float hx = eulerRadians.x * 0.5f;
        const float hy = eulerRadians.y * 0.5f;
        const float hz = eulerRadians.z * 0.5f;

        const float cx = std::cos(hx);
        const float sx = std::sin(hx);
        const float cy = std::cos(hy);
        const float sy = std::sin(hy);
        const float cz = std::cos(hz);
        const float sz = std::sin(hz);

        return {
            cx * cy * cz + sx * sy * sz,
            sx * cy * cz - cx * sy * sz,
            cx * sy * cz + sx * cy * sz,
            cx * cy * sz - sx * sy * cz
        };
    }

    [[nodiscard]] static inline Quat fromAxisAngle(const Vec3& axis, float angleRadians) noexcept
    {
        const Vec3 unitAxis = normalize(axis);
        const float halfAngle = angleRadians * 0.5f;
        const float s = std::sin(halfAngle);
        return { std::cos(halfAngle), unitAxis.x * s, unitAxis.y * s, unitAxis.z * s };
    }

    [[nodiscard]] constexpr Quat operator-() const noexcept
    {
        return { -w, -x, -y, -z };
    }
};

static_assert(sizeof(Quat) == 16);
static_assert(alignof(Quat) == 4);
static_assert(std::is_trivially_copyable_v<Quat>);
static_assert(std::is_standard_layout_v<Quat>);

[[nodiscard]] constexpr bool operator==(const Quat& a, const Quat& b) noexcept
{
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

[[nodiscard]] constexpr bool operator!=(const Quat& a, const Quat& b) noexcept
{
    return !(a == b);
}

[[nodiscard]] constexpr float dot(const Quat& a, const Quat& b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

[[nodiscard]] constexpr float lengthSquared(const Quat& q) noexcept
{
    return dot(q, q);
}

[[nodiscard]] inline float length(const Quat& q) noexcept
{
    return std::sqrt(lengthSquared(q));
}

[[nodiscard]] inline Quat normalize(const Quat& q) noexcept
{
    const float lenSq = lengthSquared(q);
    if (lenSq <= 0.0f)
    {
        return Quat::identity();
    }
    const float invLen = 1.0f / std::sqrt(lenSq);
    return { q.w * invLen, q.x * invLen, q.y * invLen, q.z * invLen };
}

[[nodiscard]] constexpr Quat conjugate(const Quat& q) noexcept
{
    return { q.w, -q.x, -q.y, -q.z };
}

[[nodiscard]] constexpr Quat operator*(const Quat& a, const Quat& b) noexcept
{
    return {
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w
    };
}

[[nodiscard]] constexpr Vec3 operator*(const Quat& q, const Vec3& v) noexcept
{
    const Vec3 qv(q.x, q.y, q.z);
    const Vec3 t = 2.0f * cross(qv, v);
    return v + q.w * t + cross(qv, t);
}

/// Extracts XYZ Euler angles in radians matching Quat::fromEuler (pitch, yaw, roll).
[[nodiscard]] inline Vec3 eulerAngles(const Quat& q) noexcept
{
    const float pitchY = 2.0f * (q.y * q.z + q.w * q.x);
    const float pitchX = q.w * q.w - q.x * q.x - q.y * q.y + q.z * q.z;
    const float pitch = (nearlyEqual(pitchX, 0.0f) && nearlyEqual(pitchY, 0.0f))
        ? 2.0f * std::atan2(q.x, q.w)
        : std::atan2(pitchY, pitchX);

    const float yaw = std::asin(clamp(-2.0f * (q.x * q.z - q.w * q.y), -1.0f, 1.0f));

    const float rollY = 2.0f * (q.x * q.y + q.w * q.z);
    const float rollX = q.w * q.w + q.x * q.x - q.y * q.y - q.z * q.z;
    const float roll = (nearlyEqual(rollX, 0.0f) && nearlyEqual(rollY, 0.0f))
        ? 0.0f
        : std::atan2(rollY, rollX);

    return { pitch, yaw, roll };
}

} // namespace rubia::math
