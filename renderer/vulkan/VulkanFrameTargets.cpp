#include "vulkan/VulkanFrameTargets.hpp"
#include "vulkan/VulkanPass.hpp"
#include "vulkan/VulkanResourceDevice.hpp"
#include <stdexcept>
#include <utility>

namespace rubia::rhi::vulkan
{
namespace
{
constexpr std::size_t kSceneResolveAttachment = render::sceneResolveAttachment;
constexpr auto kSceneSamples = static_cast<VkSampleCountFlagBits>(render::sceneSamples);

void validateSceneSampleCount(const Device& device, VkFormat colorFormat, VkFormat depthFormat)
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device.physical(), &properties);
    const auto supported = properties.limits.framebufferColorSampleCounts &
        properties.limits.framebufferDepthSampleCounts &
        properties.limits.framebufferStencilSampleCounts;
    if (!(supported & kSceneSamples))
        throw std::runtime_error("scene rendering requires 4x MSAA color and depth/stencil support");

    const auto supportsFormat = [&](VkFormat format, VkImageUsageFlags usage) {
        VkImageFormatProperties imageProperties{};
        return vkGetPhysicalDeviceImageFormatProperties(device.physical(), format,
                   VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0,
                   &imageProperties) == VK_SUCCESS &&
            (imageProperties.sampleCounts & kSceneSamples) != 0;
    };
    if (!supportsFormat(colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
        !supportsFormat(depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT))
        throw std::runtime_error("scene attachment formats do not support 4x MSAA");
}

RenderPass makeSceneRenderPass(const Device& device, VkFormat color, VkFormat depth)
{
    return createRenderPass(device, render::scenePassLayout(fromVulkanFormat(color), fromVulkanFormat(depth)));
}

std::vector<RenderTarget> makeSceneRenderTargets(
    const Device& device,
    VkRenderPass renderPass,
    VkExtent2D extent,
    uint32_t frameCount,
    VkFormat colorFormat,
    VkFormat depthFormat)
{
    RenderTarget::AttachmentInfo colorAttachment{};
    colorAttachment.format = colorFormat;
    colorAttachment.samples = kSceneSamples;
    colorAttachment.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    colorAttachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

    RenderTarget::AttachmentInfo depthAttachment{};
    depthAttachment.format = depthFormat;
    depthAttachment.samples = kSceneSamples;
    depthAttachment.usage =
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depthAttachment.aspectMask =
        VK_IMAGE_ASPECT_DEPTH_BIT |
        VK_IMAGE_ASPECT_STENCIL_BIT;

    RenderTarget::AttachmentInfo resolveAttachment = colorAttachment;
    resolveAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    resolveAttachment.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;

    RenderTarget::CreateInfo createInfo{};
    createInfo.renderPass = renderPass;
    createInfo.extent = extent;
    createInfo.attachments = {
        colorAttachment,
        depthAttachment,
        resolveAttachment
    };

    std::vector<RenderTarget> targets;
    targets.reserve(frameCount);
    for (uint32_t i = 0; i < frameCount; ++i)
    {
        targets.emplace_back(device, createInfo);
    }
    return targets;
}

RenderPass makeEditorViewportRenderPass(const Device& device, VkFormat color)
{
    return createRenderPass(device, render::editorOutputPassLayout(fromVulkanFormat(color)));
}

std::vector<RenderTarget> makeEditorViewportTargets(
    const Device& device,
    VkRenderPass renderPass,
    VkExtent2D extent,
    uint32_t frameCount,
    VkFormat colorFormat)
{
    RenderTarget::AttachmentInfo colorAttachment{};
    colorAttachment.format = colorFormat;
    colorAttachment.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    colorAttachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

    RenderTarget::CreateInfo createInfo{};
    createInfo.renderPass = renderPass;
    createInfo.extent = extent;
    createInfo.attachments = {colorAttachment};

    std::vector<RenderTarget> targets;
    targets.reserve(frameCount);
    for (uint32_t index = 0; index < frameCount; ++index)
    {
        targets.emplace_back(device, createInfo);
    }
    return targets;
}

} // namespace

void VulkanFrameTargets::create(const Device& device, const rhi::Device& resources,
    VkExtent2D extent, uint32_t count, render::OutputMode mode, render::OutputBindings& bindings)
{
    sceneColorFormat_ = device.findSupportedFormat({VK_FORMAT_R16G16B16A16_SFLOAT},
        VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT);
    sceneDepthFormat_ = device.findDepthStencilFormat();
    validateSceneSampleCount(device, sceneColorFormat_, sceneDepthFormat_);
    sceneRenderPass_ = makeSceneRenderPass(device, sceneColorFormat_, sceneDepthFormat_);
    if (mode == render::OutputMode::Editor)
    {
        editorViewportFormat_ = device.findSupportedFormat(
            {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM}, VK_IMAGE_TILING_OPTIMAL,
            VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                VK_FORMAT_FEATURE_TRANSFER_SRC_BIT);
        editorViewportRenderPass_ = makeEditorViewportRenderPass(device, editorViewportFormat_);
    }
    rebuild(device, resources, extent, count, bindings);
}

void VulkanFrameTargets::resize(const Device& device, const rhi::Device& resources,
    VkExtent2D extent, render::OutputBindings& bindings)
{
    rebuild(device, resources, extent, static_cast<uint32_t>(sceneRenderTargets_.size()), bindings);
}

void VulkanFrameTargets::rebuild(const Device& device, const rhi::Device& resources,
    VkExtent2D extent, uint32_t count, render::OutputBindings& bindings)
{
    auto scenes = makeSceneRenderTargets(device, sceneRenderPass_.get(), extent, count,
        sceneColorFormat_, sceneDepthFormat_);
    std::vector<RenderTarget> viewports;
    if (editorViewportRenderPass_)
        viewports = makeEditorViewportTargets(device, editorViewportRenderPass_.get(), extent, count,
            editorViewportFormat_);

    std::vector<rhi::TextureViewRef> views;
    for (const auto& target : scenes) views.push_back(target.view(kSceneResolveAttachment));
    auto nextBindings = bindings;
    if (bindings.layout()) nextBindings.rebind(resources, views);
    else nextBindings.create(resources, views);

    // Publish only after all allocations and descriptor writes succeeded.
    bindings = std::move(nextBindings);
    sceneRenderTargets_ = std::move(scenes);
    editorViewportTargets_ = std::move(viewports);
    if (editorViewportRenderPass_) ++editorViewportRevision_;
}

void VulkanFrameTargets::reset() noexcept
{
    editorViewportTargets_.clear();
    editorViewportRenderPass_.reset();
    sceneRenderTargets_.clear();
    sceneRenderPass_.reset();
    sceneColorFormat_ = sceneDepthFormat_ = editorViewportFormat_ = VK_FORMAT_UNDEFINED;
    ++editorViewportRevision_;
}

bool VulkanFrameTargets::ready(uint32_t count, render::OutputMode mode) const noexcept
{
    return sceneRenderPass_ && sceneRenderTargets_.size() == count &&
        (mode != render::OutputMode::Editor ||
            (editorViewportRenderPass_ && editorViewportTargets_.size() == count && editorViewportRevision_));
}

render::TextureOutput VulkanFrameTargets::viewportOutput(uint32_t slot) const
{
    const auto& target = viewport(slot);
    return {target.view(0), {target.extent().width, target.extent().height}, editorViewportRevision_};
}
} // namespace rubia::rhi::vulkan
