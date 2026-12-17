#pragma once

#include "math/Mat3.hpp"
#include "math/Mat4.hpp"
#include "math/Vec3.hpp"

#include <cmath>

namespace rubia::math
{

/// Axis-aligned bounding box represented by inclusive minimum and maximum.
struct Aabb final
{
    Vec3 minimum{0.0f};
    Vec3 maximum{0.0f};

    [[nodiscard]] Vec3 center() const noexcept
    {
        return (minimum + maximum) * 0.5f;
    }

    [[nodiscard]] Vec3 extents() const noexcept
    {
        return (maximum - minimum) * 0.5f;
    }

    [[nodiscard]] bool valid() const noexcept
    {
        return minimum.x <= maximum.x &&
            minimum.y <= maximum.y &&
            minimum.z <= maximum.z;
    }
};

/// Conservatively transforms a local AABB by an affine world transform.
[[nodiscard]] inline Aabb transformAabb(
    const Aabb& localBounds,
    const Mat4& worldTransform) noexcept
{
    const Vec3 localCenter = localBounds.center();
    const Vec3 localExtents = localBounds.extents();
    const Vec3 worldCenter = transformPoint(worldTransform, localCenter);

    const Mat3 linearTransform(worldTransform);
    Mat3 absoluteLinear(0.0f);
    for (std::size_t column = 0; column < 3; ++column)
    {
        for (std::size_t row = 0; row < 3; ++row)
        {
            absoluteLinear[column][row] =
                std::abs(linearTransform[column][row]);
        }
    }

    const Vec3 worldExtents =
        absoluteLinear * localExtents;
    return {
        worldCenter - worldExtents,
        worldCenter + worldExtents
    };
}

} // namespace rubia::math
