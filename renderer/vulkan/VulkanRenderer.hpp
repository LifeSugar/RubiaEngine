#pragma once
#include "core/Renderer.hpp"
#include "core/TextureOutput.hpp"
#include "vulkan/VulkanFrameTargets.hpp"
#include "vulkan/VulkanPresentation.hpp"
#include "vulkan/VulkanResourceDevice.hpp"
#include "vulkan/VulkanPipelineDevice.hpp"
#include "vulkan/GraphicsPipeline.hpp"

namespace rubia::rhi::vulkan
{
class VulkanContext;

/// Binds the shared Renderer session to Vulkan devices, targets and native GUI interop.
class VulkanRenderer final : public render::Renderer
{
public:
    using EditorViewportOutput = render::TextureOutput;

    /// Parameters used to create the renderer and its frame resources.
    struct CreateInfo
    {
        /// Non-owning context used for all Vulkan operations.
        VulkanContext* context = nullptr;
        /// Initial drawable size of the render target.
        VkExtent2D framebufferExtent{};
        /// Number of CPU/GPU frame slots used concurrently.
        uint32_t framesInFlight = 2;
        /// Maximum number of render objects accepted per frame.
        uint32_t maxRenderObjects = 1024;
        /// Selects direct runtime presentation or an offscreen LDR output.
        OutputMode outputMode = OutputMode::Runtime;
        /// Session-wide defaults; currently controls material parameter buffers only.
        render::ResourcePreparationOptions resourcePreparation;

        // renderPass and descriptorSetLayouts are supplied by VulkanRenderer.
        /// Bootstrap scene pipeline and pass defaults. Draws resolve their own resident
        /// shader/layout and override material blend/cull/depth state.
        GraphicsPipeline::CreateInfo graphicsPipeline;
        /// Caller-supplied final presentation pipeline settings.
        GraphicsPipeline::CreateInfo presentPipeline;
    };

    /// Creates an empty renderer.
    VulkanRenderer();
    /// Creates a renderer from the supplied settings.
    VulkanRenderer(const CreateInfo& createInfo);
    /// Releases all renderer-owned resources.
    ~VulkanRenderer() override;

    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;
    /// Renderer ownership cannot be moved because it retains context-bound state.
    VulkanRenderer(VulkanRenderer&&) = delete;
    /// Renderer ownership cannot be move-assigned.
    VulkanRenderer& operator=(VulkanRenderer&&) = delete;

    /// Creates or replaces all renderer-owned resources.
    void create(const CreateInfo& createInfo);
    /// Creates a GUI-capable swapchain without any scene assets or shaders.
    void createPresentation(const CreateInfo& createInfo);
    /// Synchronous prewarm and normal creation share this device-scoped cache.
    /// Returned ownership must be retained until any submitted GPU use completes.
    rhi::PipelineRef preparePipeline(const GraphicsPipeline::CreateInfo& info);
    /// Adds scene rendering to an existing presentation session.
    void createSceneResources(
        const GraphicsPipeline::CreateInfo& graphicsPipeline,
        const GraphicsPipeline::CreateInfo& presentPipeline,
        uint32_t maxRenderObjects = 1024);
    void createPreparedSceneResources(std::shared_ptr<const render::PreparedMaterialTemplate>,
        std::shared_ptr<const render::PreparedShaderProgram>, uint32_t maxRenderObjects) override;
    /// Releases all renderer-owned resources and cached frame data.
    void reset() noexcept;
    /// Waits until all device work has completed.
    void waitIdle() const override;
    /// Rebuilds resources that depend on the framebuffer size.
    void resize(VkExtent2D framebufferExtent);
    /// Rebuilds Editor scene outputs at the Scene View's pixel dimensions.
    void resizeEditorViewport(VkExtent2D extent);
    /// Returns the current swapchain extent.
    [[nodiscard]] VkExtent2D extent() const noexcept
    {
        const auto output = presentation_ ? presentation_->output() : rhi::OutputDescription{};
        return {output.width, output.height};
    }
    /// Returns the render pass used to write the presentation image.
    [[nodiscard]] VkRenderPass presentRenderPass() const noexcept
    {
        return presentation_ ? presentation_->renderPass() : VK_NULL_HANDLE;
    }
    /// Returns the number of images in the current presentation swapchain.
    [[nodiscard]] uint32_t swapchainImageCount() const noexcept
    {
        return presentation_ ? presentation_->imageCount() : 0;
    }
    /// Returns one offscreen LDR image suitable for sampling.
    [[nodiscard]] EditorViewportOutput editorViewportOutput(
        uint32_t frameIndex) const;
    struct ViewportCapture
    {
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> rgba;
    };
    /// Blocking tooling readback. Main thread, outside recording; frameIndex must
    /// have rendered since the last viewport resize. Restores the sampling layout.
    [[nodiscard]] ViewportCapture captureEditorViewport(uint32_t frameIndex);

private:
    bool presentationFailed() const noexcept override { return !presentation_ || presentation_->failed(); }
    bool hasSceneResources() const noexcept override;
    void releaseSceneResources() noexcept override;
    void recordPasses(rhi::AcquiredFrame&, rhi::CommandEncoder&, uint32_t slot,
        render::FramePasses&, const render::PreparedDrawList*, const render::GuiOverlay*) override;
    /// Completes pipeline settings with renderer-owned layouts and render pass.
    [[nodiscard]] GraphicsPipeline::CreateInfo makePipelineCreateInfo() const;
    /// Completes final presentation pipeline settings.
    [[nodiscard]] GraphicsPipeline::CreateInfo
    makePresentPipelineCreateInfo() const;

    /// Non-owning context that must outlive the renderer.
    VulkanContext* context_ = nullptr;
    /// Pipeline settings retained for swapchain-driven rebuilds.
    GraphicsPipeline::CreateInfo pipelineCreateInfo_;
    /// Presentation pipeline settings retained for format-driven rebuilds.
    GraphicsPipeline::CreateInfo presentPipelineCreateInfo_;
    std::unique_ptr<VulkanResourceDevice> resourceDevice_;
    /// Owns native presentation and submission behind backend-neutral interfaces.
    std::unique_ptr<VulkanPresentation> presentation_;
    std::unique_ptr<VulkanPipelineDevice> pipelineDevice_;
    std::unique_ptr<VulkanUploadService> uploads_;
    std::unique_ptr<VulkanUploadAdapter> resourceUploads_;
    VulkanFrameTargets targets_;
};

} // namespace rubia::rhi::vulkan
