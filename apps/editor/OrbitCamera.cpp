#include "OrbitCamera.hpp"

#include "asset/AssetManager.hpp"
#include "render/SceneRenderExtractor.hpp"
#include "scene/Scene.hpp"

#include <algorithm>
#include <cmath>

namespace rubia::editor
{
namespace
{
std::vector<render::RenderCandidate> instanceDraws(const scene::Scene& scene,
                                                   const asset::AssetManager& assets,
                                                   uint32_t index, render::LayerMask mask)
{
    if (index >= scene.nodes().size())
        return {};
    auto node = scene.nodes()[index];
    if (!node.model || !node.layerMask.intersects(mask))
        return {};
    while (node.parent != scene::kInvalidSceneNodeIndex)
    {
        const auto& parent = scene.nodes()[node.parent];
        node.localTransform = parent.localTransform * node.localTransform;
        node.parent = parent.parent;
    }
    return render::SceneRenderExtractor{}.extract(scene::Scene({"Instance", {node}}), assets);
}
} // namespace

OrbitCamera::OrbitCamera()
{
    reset();
}

void OrbitCamera::reset()
{
    pivot_ = {};
    distance_ = 6.0f;
    setAngles(32, -23);
}

void OrbitCamera::restore(math::Vec3 pivot, float distance, float yaw, float pitch)
{
    pivot_ = pivot;
    distance_ = distance;
    setAngles(yaw, pitch);
}

void OrbitCamera::update()
{
    camera_.setPosition(pivot_ - camera_.getForwardVector() * distance_);
    auto config = camera_.getConfig();
    config.nearPlane = distance_ * 0.001f;
    config.farPlane = std::max(100.0f, distance_ * 100.0f);
    camera_.setConfig(config);
    camera_.Update();
}

void OrbitCamera::setAspect(float aspect)
{
    if (std::isfinite(aspect) && aspect > 0)
        camera_.setAspect(aspect);
}

void OrbitCamera::frame(const math::Aabb& bounds)
{
    if (!bounds.valid())
        return;
    const auto config = camera_.getConfig();
    const float vertical = math::radians(config.fov * 0.5f);
    const float horizontal = std::atan(std::tan(vertical) * config.aspectRatio);
    pivot_ = bounds.center();
    distance_ = std::max(0.01f, math::length(bounds.extents())) * 1.1f /
                std::sin(std::min(vertical, horizontal));
    update();
}

void OrbitCamera::setAngles(float yaw, float pitch)
{
    camera_.setRotation({std::clamp(pitch, -90.0f, 90.0f), std::remainder(yaw, 360.0f), 0});
    update();
}

void OrbitCamera::orbit(float yaw, float pitch)
{
    const auto rotation = camera_.getRotation();
    setAngles(rotation.y + yaw, rotation.x + pitch);
}

void OrbitCamera::pan(float right, float up)
{
    const float height = 2 * distance_ * std::tan(math::radians(camera_.getConfig().fov * 0.5f));
    pivot_ = pivot_ + (camera_.getRightVector() * right + camera_.getUpVector() * up) * height;
    update();
}

void OrbitCamera::zoom(float steps)
{
    distance_ = std::clamp(distance_ * std::exp(-steps * 0.14f), 0.001f, 1.0e7f);
    update();
}

math::Vec3 OrbitCamera::ray(float ndcX, float ndcY) const
{
    const auto config = camera_.getConfig();
    const float tangent = std::tan(math::radians(config.fov * 0.5f));
    return math::normalize(camera_.getForwardVector() +
                           camera_.getRightVector() * (ndcX * tangent * config.aspectRatio) +
                           camera_.getUpVector() * (ndcY * tangent));
}

std::optional<math::Vec4> OrbitCamera::projectedBounds(const scene::Scene& scene,
                                                       const asset::AssetManager& assets,
                                                       uint32_t index) const
{
    using namespace math;
    std::optional<Vec4> rect;
    // Follow the silhouette on small models. Bound per-frame CPU work on
    // large imports by projecting the eight corners of the remaining meshes.
    std::size_t budget = 16384;
    for (const auto& item : instanceDraws(scene, assets, index, camera_.getCullingMask()))
    {
        if (item.submeshIndex != 0)
            continue;
        const auto& mesh = assets.mesh(item.mesh);
        const auto& bounds = mesh.localBounds();
        const auto mvp = camera_.getViewProjectionMatrix() * item.objectData.world;
        const bool detailed = mesh.vertices().size() <= budget;
        if (detailed)
            budget -= mesh.vertices().size();
        const auto size = detailed ? mesh.vertices().size() : 8;
        for (std::size_t i = 0; i < size; ++i)
        {
            const auto point = detailed ? mesh.vertices()[i].position
                                        : Vec3(i & 1 ? bounds.maximum.x : bounds.minimum.x,
                                               i & 2 ? bounds.maximum.y : bounds.minimum.y,
                                               i & 4 ? bounds.maximum.z : bounds.minimum.z);
            const auto p = mvp * Vec4(point, 1);
            if (p.z <= 0 || p.w <= 0)
                return {}; // eye intersects the box
            const float x = p.x / p.w, y = p.y / p.w;
            if (!rect)
                rect = Vec4(x, y, x, y);
            rect->x = std::min(rect->x, x);
            rect->y = std::min(rect->y, y);
            rect->z = std::max(rect->z, x);
            rect->w = std::max(rect->w, y);
        }
    }
    return rect;
}

std::optional<uint32_t> OrbitCamera::pick(const scene::Scene& scene,
                                          const asset::AssetManager& assets, float ndcX,
                                          float ndcY) const
{
    const auto origin = camera_.getPosition();
    const auto direction = ray(ndcX, ndcY);
    auto closest = camera_.getConfig().farPlane;
    std::optional<uint32_t> result;
    // Only run on a click. Test each instance in world space, including its ancestors.
    for (uint32_t index = 0; index < scene.nodes().size(); ++index)
    {
        for (const auto& candidate : instanceDraws(scene, assets, index, camera_.getCullingMask()))
        {
            const auto& bounds = candidate.worldBounds;
            float start = camera_.getConfig().nearPlane;
            float end = closest;
            for (int i = 0; i < 3; ++i)
            {
                if (std::abs(direction[i]) < 1e-7f)
                {
                    if (origin[i] < bounds.minimum[i] || origin[i] > bounds.maximum[i])
                        end = -1.0f;
                    continue;
                }
                const float a = (bounds.minimum[i] - origin[i]) / direction[i];
                const float b = (bounds.maximum[i] - origin[i]) / direction[i];
                start = std::max(start, std::min(a, b));
                end = std::min(end, std::max(a, b));
            }
            if (start <= end && start < closest)
            {
                closest = start;
                result = index;
            }
        }
    }
    return result;
}

} // namespace rubia::editor
