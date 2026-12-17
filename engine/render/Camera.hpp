#pragma once
#include "math/Mat4.hpp"
#include "math/Vec3.hpp"
#include "render/RenderView.hpp"

#include <cstdint>

namespace rubia::render
{

class Camera
{
public:
    struct Config
    {
        float fov = 45.0f;
        float aspectRatio = 16.0f/9.0f;
        float nearPlane = 0.1f;
        float farPlane = 100.0f;
    };

public:
    Camera();
    ~Camera() = default;

    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    void setConfig(const Config &config);
    const Config &getConfig() const;

    void setPosition(const math::Vec3 &position);
    const math::Vec3 &getPosition() const;

    void setRotation(const math::Vec3 &rotation);
    const math::Vec3 &getRotation() const;

    /// Selects the scene layers visible from this camera.
    void setCullingMask(LayerMask cullingMask) noexcept;
    [[nodiscard]] LayerMask getCullingMask() const noexcept;
    void setCullingFlags(CullingFlags cullingFlags) noexcept;
    [[nodiscard]] CullingFlags getCullingFlags() const noexcept;

    const math::Mat4 &getViewMatrix() const;
    /// Logical Y-up, zero-to-one depth projection; backend correction is
    /// applied only when Renderer uploads camera data to the GPU.
    const math::Mat4 &getProjectionMatrix() const;
    const math::Mat4 &getViewProjectionMatrix() const;
    [[nodiscard]] CameraGpuData getGpuData() const;
    /// Creates a consistent immutable snapshot for one render flow.
    [[nodiscard]] RenderView makeRenderView() const;
    [[nodiscard]] RenderViewId viewId() const noexcept
    {
        return m_viewId;
    }
    [[nodiscard]] uint64_t gpuDataRevision() const noexcept
    {
        return m_gpuDataRevision;
    }

    void setAspect(float aspect);

    math::Vec3 getForwardVector() const;
    math::Vec3 getRightVector() const;
    math::Vec3 getUpVector() const;

    void Update();

private:
    math::Vec3 m_position;
    math::Vec3 m_rotation;
    Config m_config;
    LayerMask m_cullingMask = LayerMask::all();
    CullingFlags m_cullingFlags = CullingFlags::All;

    mutable math::Mat4 m_viewMatrix;
    mutable math::Mat4 m_projectionMatrix;
    mutable math::Mat4 m_viewProjectionMatrix;

    mutable bool m_isViewDirty = true;
    mutable bool m_isProjectionDirty = true;
    RenderViewId m_viewId;
    uint64_t m_gpuDataRevision = 1;

private:
    void markGpuDataChanged();
    void recalculateViewMatrix() const;
    void recalculateProjectionMatrix() const;
};

} // namespace rubia::render
