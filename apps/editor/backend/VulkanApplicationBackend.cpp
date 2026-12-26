#include "backend/VulkanApplicationBackend.hpp"

#include "vulkan_glfw/Surface.hpp"
#include "imgui/GlfwGuiPlatform.hpp"
#include "imgui/VulkanGuiRenderer.hpp"

#include <utility>

namespace rubia::editor
{

VulkanApplicationBackend::VulkanApplicationBackend(platform::glfw::Window& window,
                                                   const BackendConfig& config)
    : window_(window)
{
    rhi::vulkan::VulkanContext::CreateInfo contextInfo;
    contextInfo.enableValidationLayers = config.validation;
    contextInfo.preferIntegratedGpu = config.preferIntegratedGpu;
    context_.create(contextInfo, integration::vulkan_glfw::requiredInstanceExtensions(),
                    [this](VkInstance instance) {
                        return integration::vulkan_glfw::createSurface(window_, instance);
                    });

    const auto extent = window_.framebufferExtent();
    rhi::vulkan::VulkanRenderer::CreateInfo rendererInfo;
    rendererInfo.context = &context_;
    rendererInfo.framebufferExtent = {extent.width, extent.height};
    rendererInfo.framesInFlight = config.framesInFlight;
    rendererInfo.outputMode = config.outputMode;
    rendererInfo.resourcePreparation = config.resourcePreparation;
    renderer_.createPresentation(rendererInfo);
}

VulkanApplicationBackend::~VulkanApplicationBackend()
{
    // Includes partial startup/exception unwinding; renderer dies before device.
    try
    {
        context_.waitIdle();
    }
    catch (...)
    {
    }
}

platform::Extent2D VulkanApplicationBackend::extent() const noexcept
{
    const auto extent = renderer_.extent();
    return {extent.width, extent.height};
}

void VulkanApplicationBackend::resize(platform::Extent2D extent)
{
    renderer_.resize({extent.width, extent.height});
}

render::RenderResult VulkanApplicationBackend::render(const render::RenderFrame& frame,
                                                      const render::RenderAssetStore& assets,
                                                      const render::GuiOverlay* gui)
{
    return renderer_.render(frame, assets, gui);
}

render::RenderResult VulkanApplicationBackend::renderGui(const render::GuiOverlay* gui)
{
    return renderer_.renderGui(gui);
}

void VulkanApplicationBackend::beginScenePreparation(render::RenderAssetStore& assets,
                                                     render::SceneResourceRequest request)
{
    renderer_.beginScenePreparation(assets, std::move(request));
}

std::unique_ptr<integration::imgui::GuiRendererBackend>
VulkanApplicationBackend::createGuiRenderer()
{
    return std::make_unique<integration::imgui::VulkanGuiRenderer>(context_, renderer_);
}

std::unique_ptr<integration::imgui::GuiPlatformBackend>
VulkanApplicationBackend::createGuiPlatform()
{
    return integration::imgui::makeGlfwGuiPlatform(
        window_.nativeHandle(),
        integration::imgui::GlfwGuiClientApi::Vulkan);
}

} // namespace rubia::editor
