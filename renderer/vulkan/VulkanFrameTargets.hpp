#pragma once
#include "core/TextureOutput.hpp"
#include "passes/FramePipeline.hpp"
#include "passes/OutputBindings.hpp"
#include "vulkan/RenderPass.hpp"
#include "vulkan/RenderTarget.hpp"

namespace rubia::rhi::vulkan
{
/// Scene and optional editor attachments share a size and one target per CPU slot.
class VulkanFrameTargets final
{
public:
    void create(const Device&, const rhi::Device&, VkExtent2D, uint32_t slotsCount,
        render::OutputMode, render::OutputBindings&);
    // Caller discards recorded uses first. Keep compatible passes across size changes.
    void resize(const Device&, const rhi::Device&, VkExtent2D, render::OutputBindings&);
    void reset() noexcept;
    bool ready(uint32_t count, render::OutputMode mode) const noexcept;
    const RenderPass& scenePass() const noexcept { return sceneRenderPass_; }
    const RenderPass& viewportPass() const noexcept { return editorViewportRenderPass_; }
    const RenderTarget& scene(uint32_t slot) const { return sceneRenderTargets_.at(slot); }
    const RenderTarget& viewport(uint32_t slot) const { return editorViewportTargets_.at(slot); }
    VkFormat viewportFormat() const noexcept { return editorViewportFormat_; }
    render::TextureOutput viewportOutput(uint32_t slot) const;

private:
    void rebuild(const Device&, const rhi::Device&, VkExtent2D, uint32_t count, render::OutputBindings&);
    /// Render pass describing the offscreen linear-color and depth outputs.
    RenderPass sceneRenderPass_;
    /// One independently reusable offscreen framebuffer per frame slot.
    std::vector<RenderTarget> sceneRenderTargets_;
    /// Linear HDR color format shared by the scene targets.
    VkFormat sceneColorFormat_ = VK_FORMAT_UNDEFINED;
    /// Depth-stencil format shared by the scene targets.
    VkFormat sceneDepthFormat_ = VK_FORMAT_UNDEFINED;
    /// Render pass that tone maps HDR scene color into an Editor LDR image.
    RenderPass editorViewportRenderPass_;
    /// One offscreen LDR image per frame slot.
    std::vector<RenderTarget> editorViewportTargets_;
    VkFormat editorViewportFormat_ = VK_FORMAT_UNDEFINED;
    uint64_t editorViewportRevision_ = 0;
};
} // namespace rubia::rhi::vulkan
