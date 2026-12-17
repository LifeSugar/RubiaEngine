#pragma once

#include "math/Mat4.hpp"

namespace rubia::editor
{

/// Draws a read-only translation/rotation/scale view of one transform.
class TransformPanel final
{
public:
    enum class Space
    {
        LocalToParent,
        World
    };

    void draw(const math::Mat4& transform, Space space) const;
};

} // namespace rubia::editor
