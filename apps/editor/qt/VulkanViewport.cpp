#include "VulkanViewport.hpp"
#include <algorithm>

#include "Workspace.hpp"
#include "vulkan/VulkanContext.hpp"
#include "vulkan/VulkanRenderer.hpp"
#include "render/CullingSystem.hpp"
#include "render/RenderListBuilder.hpp"
#include "render/SceneRenderExtractor.hpp"
#include <QPlatformSurfaceEvent>
#if !defined(Q_OS_MACOS) && QT_CONFIG(vulkan)
#include <QVersionNumber>
#include <QVulkanInstance>
#endif

#include <cmath>

namespace rubia::editor::qt
{
#ifdef Q_OS_MACOS
std::function<void()> createMetalSurface(QWindow& window, rhi::vulkan::VulkanContext& context);
#endif
namespace
{
render::RenderFrame buildViewportFrame(const Workspace& workspace, QSize viewport)
{
    const auto& camera = workspace.view.camera();
    const auto& content = workspace.content;
    auto candidates = render::SceneRenderExtractor{}.extract(workspace.scene, content.assets);

    // Keep the grid out of the editable hierarchy, picking and camera framing.
    render::RenderCandidate grid;
    grid.mesh = content.grid;
    grid.material = content.gridMaterial;
    grid.boundsCullingMode = render::BoundsCullingMode::Disabled;
    const float tangent = std::tan(math::radians(camera.getConfig().fov * 0.5f));
    const auto spacing = std::pow(10.0f, std::floor(std::log10(workspace.view.distance() * 0.4f)));
    grid.objectData.world = math::Mat4(
        math::Vec4(camera.getRightVector() * (tangent * camera.getConfig().aspectRatio), 0),
        math::Vec4(camera.getUpVector() * tangent, 0), math::Vec4(camera.getForwardVector(), 0),
        math::Vec4(0, 0, 0, workspace.showGrid ? spacing : 0.0f));
    // This screen-space triangle has no normals. Use its spare columns for
    // editor_grid.hlsl so selection feedback needs no second pass or readback.
    const auto box = workspace.selectionRect(viewport);
    grid.objectData.normalMatrix[0] = {float(box.left()), float(box.top()), float(box.right()),
                                       float(box.bottom())};
    grid.objectData.normalMatrix[1] = {float(viewport.width()), float(viewport.height()), 0, 0};
    candidates.push_back(grid);
    auto view = camera.makeRenderView();
    const auto visible = render::CullingSystem{}.cull(candidates, view);
    return {view, render::RenderListBuilder{}.build(candidates, visible, view, content.assets)};
}
} // namespace

struct VulkanViewport::State
{
#if !defined(Q_OS_MACOS) && QT_CONFIG(vulkan)
    QVulkanInstance instance;
#endif
    rhi::vulkan::VulkanContext context;
    render::RenderAssetStore assets;
    rhi::vulkan::VulkanRenderer renderer;
    render::ResourcePreparationSession preparation{renderer, assets};
#ifdef Q_OS_MACOS
    std::function<void()> resizeLayer;
#endif
    QSize requestedSize;
    std::optional<uint32_t> lastSlot;
    asset::AssetDomainId domain;
    bool restoring = false;
    bool active = false;
};

VulkanViewport::VulkanViewport(Workspace& workspace, Output output)
    : state_(std::make_unique<State>()), workspace_(workspace), output_(output)
{
#ifdef Q_OS_MACOS
    setSurfaceType(QSurface::MetalSurface);
#elif QT_CONFIG(vulkan)
    auto& instance = state_->instance;
    instance.setApiVersion(QVersionNumber(1, 3, 0));
    if (qEnvironmentVariableIsSet("RUBIA_QT_VALIDATION"))
        instance.setLayers({"VK_LAYER_KHRONOS_validation"});
    if (!instance.create())
        throw std::runtime_error("Could not create the Qt Vulkan instance");
    setSurfaceType(QSurface::VulkanSurface);
    setVulkanInstance(&instance);
#else
    throw std::runtime_error("This Qt build does not include Vulkan support");
#endif
}

VulkanViewport::~VulkanViewport()
{
    shutdown();
    destroy(); // release Qt's surface before the instance
#if !defined(Q_OS_MACOS) && QT_CONFIG(vulkan)
    setVulkanInstance(nullptr);
#endif
}

void VulkanViewport::shutdown()
{
    if (stopped_)
        return;
    stopped_ = true;
    if (state_->active)
        workspace_.stop(&state_->preparation);
    state_->preparation.cancelAll();
    state_->renderer.reset();
    state_->assets.reset();
    state_->context.reset();
    state_->active = false;
    state_->lastSlot.reset();
}

bool VulkanViewport::event(QEvent* event)
{
    if (event->type() == QEvent::PlatformSurface &&
        static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() ==
            QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
        shutdown();
    if (event->type() == QEvent::Expose || event->type() == QEvent::Resize)
        dirty_ = true;
    return QWindow::event(event);
}

bool VulkanViewport::ready() const
{
    return state_->active;
}

QSize VulkanViewport::renderSize() const
{
    const auto extent = state_->renderer.extent();
    return QSize(int(extent.width), int(extent.height));
}

QString VulkanViewport::deviceName() const
{
    if (!state_->context)
        return {};
    VkPhysicalDeviceProperties info{};
    vkGetPhysicalDeviceProperties(state_->context.device().physical(), &info);
    return QString::fromUtf8(info.deviceName);
}

QImage VulkanViewport::captureTexture() const
{
    if (output_ != Output::Texture || !state_->lastSlot)
        return {};
    const auto image = state_->renderer.captureEditorViewport(*state_->lastSlot);
    return QImage(image.rgba.data(), int(image.width), int(image.height), QImage::Format_RGBA8888)
        .copy();
}

void VulkanViewport::tick()
{
    if (stopped_)
        throw std::runtime_error("The native viewport surface was closed");
    auto& s = *state_;
    const QSize pixels = size() * devicePixelRatio();
    const bool drawable = isExposed() && !pixels.isEmpty();
    const VkExtent2D extent{uint32_t(pixels.width()), uint32_t(pixels.height())};
    if (workspace_.loading())
    {
        workspace_.advance(&s.preparation, false);
        if (workspace_.loading())
            return;
    }
    if (s.domain && s.domain != workspace_.content.assets.domain())
    {
        s.preparation.cancelAll();
        s.renderer.reset();
        s.assets.reset();
        s.domain.reset();
        s.lastSlot.reset();
        s.active = false;
        dirty_ = true;
    }
    if (!s.domain)
    {
        if (!drawable || !workspace_.loaded())
            return;
        if (!s.context)
        {
#ifdef Q_OS_MACOS
            s.resizeLayer = createMetalSurface(*this, s.context);
#elif QT_CONFIG(vulkan)
            s.context.attach(s.instance.vkInstance(), QVulkanInstance::surfaceForWindow(this),
                             VK_API_VERSION_1_3);
#endif
        }
        rhi::vulkan::VulkanRenderer::CreateInfo info;
        info.context = &s.context;
        info.framebufferExtent = extent;
        if (output_ == Output::Texture)
            info.outputMode = rhi::vulkan::VulkanRenderer::OutputMode::Editor;
        s.renderer.createPresentation(info);
        s.requestedSize = pixels;
        const auto& content = workspace_.content;
        auto request = render::makeSceneResourceRequest(
            content.assets, content.assets.modelHandles(), content.defaults.materialTemplate,
            content.defaults.presentProgram, 1025);
        request.meshes.push_back(content.assets.snapshot(content.grid));
        s.renderer.beginScenePreparation(s.assets, std::move(request));
        s.domain = content.assets.domain();
    }
    s.preparation.advance();
    if (!s.active)
    {
        const auto status = s.renderer.scenePreparationStatus();
        if (status.state == render::ScenePreparationState::Failed)
            throw std::runtime_error(status.error);
        if (status.state != render::ScenePreparationState::Ready)
            return;
        s.renderer.activatePreparedScene();
        s.active = true;
        std::vector<asset::MaterialAssetHandle> overrides;
        for (const auto& node : workspace_.scene.nodes())
            if (node.materialOverride && std::find(overrides.begin(), overrides.end(),
                                                   node.materialOverride) == overrides.end())
                overrides.push_back(node.materialOverride);
        s.restoring = !overrides.empty();
        workspace_.controller.prepareMaterials(std::move(overrides));
        workspace_.report(tr("Vulkan ready on %1").arg(deviceName()));
    }
    workspace_.advance(&s.preparation, false);
    if (s.restoring)
    {
        if (workspace_.busy())
            return;
        if (workspace_.controller.failed())
            throw std::runtime_error(workspace_.controller.message());
        s.restoring = false;
        dirty_ = true;
    }
    if (!drawable)
        return;
    if (resize_ || pixels != s.requestedSize)
    {
#ifdef Q_OS_MACOS
        s.resizeLayer();
#endif
        s.renderer.resize(extent);
        s.lastSlot.reset();
        if (output_ == Output::Texture)
            s.renderer.resizeEditorViewport(s.renderer.extent());
        s.requestedSize = pixels;
        resize_ = false;
        dirty_ = true;
    }
    if (!dirty_)
        return;

    const auto output = s.renderer.extent();
    workspace_.view.setAspect(float(output.width) / float(output.height));
    const auto frame = buildViewportFrame(workspace_, size());
#if !defined(Q_OS_MACOS) && QT_CONFIG(vulkan)
    s.instance.presentAboutToBeQueued(this);
#endif
    const auto slot = s.renderer.currentFrameIndex();
    const auto result = s.renderer.render(frame, s.assets);
#if !defined(Q_OS_MACOS) && QT_CONFIG(vulkan)
    if (render::wasSubmitted(result))
        s.instance.presentQueued(this);
#endif
    if (render::wasSubmitted(result))
    {
        s.lastSlot = slot;
        ++frames_;
    }
    resize_ = render::needsResize(result);
    dirty_ = resize_ || !render::wasSubmitted(result);
}
} // namespace rubia::editor::qt
