#include "render/Camera.hpp"
#include "math/Quat.hpp"

#include <limits>

namespace rubia::render
{

Camera::Camera()
    : m_position(0.0f, 0.0f, 0.0f)
    , m_rotation(0.0f, 0.0f, 0.0f)
    , m_config()
    , m_viewMatrix(1.0f)
    , m_projectionMatrix(1.0f)
    , m_viewProjectionMatrix(1.0f)
    , m_isViewDirty(true)
    , m_isProjectionDirty(true)
    , m_viewId(RenderViewId::generate())
{
}

void Camera::setConfig(const Config &config)
{
    if (m_config.fov != config.fov ||
        m_config.aspectRatio != config.aspectRatio ||
        m_config.nearPlane != config.nearPlane ||
        m_config.farPlane != config.farPlane)
    {
        m_config = config;
        m_isProjectionDirty = true;
        markGpuDataChanged();
    }
}

const Camera::Config &Camera::getConfig() const
{
    return this -> m_config;
}

void Camera::setPosition(const math::Vec3 &position)
{
    if (m_position != position)
    {
        m_position = position;
        m_isViewDirty = true;
        markGpuDataChanged();
    }
}

const math::Vec3 &Camera::getPosition() const
{
    return m_position;
}

void Camera::setRotation(const math::Vec3 &rotation)
{
    if (m_rotation != rotation)
    {
        m_rotation = rotation;
        m_isViewDirty = true;
        markGpuDataChanged();
    }
}

const math::Vec3 &Camera::getRotation() const
{
    return m_rotation;
}

void Camera::setCullingMask(
    LayerMask cullingMask) noexcept
{
    m_cullingMask = cullingMask;
}

LayerMask Camera::getCullingMask() const noexcept
{
    return m_cullingMask;
}

void Camera::setCullingFlags(
    CullingFlags cullingFlags) noexcept
{
    m_cullingFlags = cullingFlags;
}

CullingFlags Camera::getCullingFlags() const noexcept
{
    return m_cullingFlags;
}

const math::Mat4 &Camera::getViewMatrix() const
{
    if (m_isViewDirty)
    {
        recalculateViewMatrix();
    }
    return m_viewMatrix;
}

const math::Mat4 &Camera::getProjectionMatrix() const
{
    if (m_isProjectionDirty)
    {
        recalculateProjectionMatrix();
    }
    return m_projectionMatrix;
}

const math::Mat4 &Camera::getViewProjectionMatrix() const
{
    if (m_isViewDirty)
    {
        recalculateViewMatrix();
    }
    if (m_isProjectionDirty)
    {
        recalculateProjectionMatrix();
    }
    m_viewProjectionMatrix = m_projectionMatrix * m_viewMatrix;
    return m_viewProjectionMatrix;
}

CameraGpuData Camera::getGpuData() const
{
    CameraGpuData data{};
    data.viewProjection = getViewProjectionMatrix();
    data.worldPosition = math::Vec4(m_position, 1.0f);
    return data;
}

RenderView Camera::makeRenderView() const
{
    RenderView view{};
    view.id = m_viewId;
    view.gpuDataRevision = m_gpuDataRevision;
    view.viewMatrix = getViewMatrix();
    view.projectionMatrix = getProjectionMatrix();
    view.viewProjectionMatrix = getViewProjectionMatrix();
    view.worldPosition = m_position;
    view.gpuData.viewProjection = view.viewProjectionMatrix;
    view.gpuData.worldPosition = math::Vec4(m_position, 1.0f);
    view.cullingMask = m_cullingMask;
    view.cullingFlags = m_cullingFlags;
    return view;
}

void Camera::setAspect(float aspect)
{
    if (m_config.aspectRatio != aspect)
    {
        m_config.aspectRatio = aspect;
        m_isProjectionDirty = true;
        markGpuDataChanged();
    }
}

math::Vec3 Camera::getForwardVector() const
{
    const math::Vec3 eulerRad = math::radians(m_rotation);
    const math::Quat q = math::Quat::fromEuler(eulerRad);
    const math::Vec3 forward = q * math::Vec3(0.0f, 0.0f, -1.0f);
    return math::normalize(forward);
}

math::Vec3 Camera::getRightVector() const
{
    const math::Vec3 eulerRad = math::radians(m_rotation);
    const math::Quat q = math::Quat::fromEuler(eulerRad);
    const math::Vec3 right = q * math::Vec3(1.0f, 0.0f, 0.0f);
    return math::normalize(right);
}

math::Vec3 Camera::getUpVector() const
{
    const math::Vec3 eulerRad = math::radians(m_rotation);
    const math::Quat q = math::Quat::fromEuler(eulerRad);
    const math::Vec3 up = q * math::Vec3(0.0f, 1.0f, 0.0f);
    return math::normalize(up);
}

void Camera::Update()
{
    if (m_isViewDirty)
    {
        recalculateViewMatrix();
    }
    if (m_isProjectionDirty)
    {
        recalculateProjectionMatrix();
    }
}

void Camera::markGpuDataChanged()
{
    if (m_gpuDataRevision == std::numeric_limits<uint64_t>::max())
    {
        // Rotate the identity as well so a wrapped revision cannot match a
        // snapshot cached for this Camera's previous revision cycle.
        m_viewId = RenderViewId::generate();
        m_gpuDataRevision = 1;
    }
    else
    {
        ++m_gpuDataRevision;
    }
}

void Camera::recalculateViewMatrix() const
{
    const math::Vec3 forward = getForwardVector();
    const math::Vec3 up = getUpVector();
    m_viewMatrix = math::lookAt(m_position, m_position + forward, up);
    m_isViewDirty = false;
}

void Camera::recalculateProjectionMatrix() const
{
    m_projectionMatrix = math::perspective(
        math::radians(m_config.fov),
        m_config.aspectRatio,
        m_config.nearPlane,
        m_config.farPlane
    );
    m_isProjectionDirty = false;
}

} // namespace rubia::render

