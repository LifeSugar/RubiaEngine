#pragma once

#include "math/Aabb.hpp"
#include "render/Camera.hpp"
#include <optional>

namespace rubia::scene
{
class Scene;
}
namespace rubia::asset
{
class AssetManager;
}

namespace rubia::editor
{

/// Input deltas are in degrees, viewport heights, and wheel steps. No screen
/// units or window-system conventions cross the editor boundary.
class OrbitCamera final
{
public:
    OrbitCamera();
    void setAspect(float aspect);
    void setAngles(float yaw, float pitch);
    void orbit(float yaw, float pitch);
    void pan(float right, float up);
    void zoom(float steps);
    void frame(const math::Aabb& bounds);
    void reset();
    math::Vec3 pivot() const { return pivot_; }
    void restore(math::Vec3 pivot, float distance, float yaw, float pitch);
    [[nodiscard]] const render::Camera& camera() const noexcept { return camera_; }
    [[nodiscard]] float distance() const noexcept { return distance_; }
    [[nodiscard]] math::Vec3 ray(float ndcX, float ndcY) const;
    /// Projected min/max XY in the camera's Y-up clip space, before backend correction.
    [[nodiscard]] std::optional<math::Vec4> projectedBounds(const scene::Scene& scene,
                                                            const asset::AssetManager& assets,
                                                            uint32_t index) const;
    [[nodiscard]] std::optional<uint32_t> pick(const scene::Scene& scene,
                                               const asset::AssetManager& assets, float ndcX,
                                               float ndcY) const;

private:
    void update();
    render::Camera camera_;
    math::Vec3 pivot_{0.0f};
    float distance_ = 6.0f;
};

} // namespace rubia::editor
