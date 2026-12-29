#include "math/Frustum.hpp"

#include <cmath>
#include <stdexcept>

namespace rubia::math
{
namespace
{

Plane normalizedPlane(const Vec4& coefficients)
{
    const Vec3 normal(coefficients);
    const float len = length(normal);
    if (!std::isfinite(len) || len <= 0.0f)
    {
        throw std::invalid_argument(
            "view projection produced a degenerate frustum plane");
    }
    return {
        normal / len,
        coefficients.w / len
    };
}

} // namespace

Frustum Frustum::fromViewProjection(
    const Mat4& viewProjection)
{
    const Vec4 row0 = viewProjection.row(0);
    const Vec4 row1 = viewProjection.row(1);
    const Vec4 row2 = viewProjection.row(2);
    const Vec4 row3 = viewProjection.row(3);

    Frustum frustum{};
    frustum.planes_ = {
        normalizedPlane(row3 + row0), // Left:   x + w >= 0
        normalizedPlane(row3 - row0), // Right:  w - x >= 0
        normalizedPlane(row3 + row1), // Bottom: y + w >= 0
        normalizedPlane(row3 - row1), // Top:    w - y >= 0
        normalizedPlane(row2),        // Near:   z >= 0 (zero-to-one depth)
        normalizedPlane(row3 - row2)  // Far:    w - z >= 0
    };
    return frustum;
}

bool Frustum::intersects(const Aabb& bounds) const noexcept
{
    if (!bounds.valid())
    {
        return false;
    }

    const Vec3 center = bounds.center();
    const Vec3 extents = bounds.extents();
    for (const Plane& plane : planes_)
    {
        const float centerDistance =
            dot(plane.normal, center) +
            plane.distance;
        const float projectedRadius = dot(
            abs(plane.normal),
            extents);
        if (centerDistance + projectedRadius < 0.0f)
        {
            return false;
        }
    }
    return true;
}

} // namespace rubia::math
