#include "VulkanPipelineDevice.hpp"

#include <set>
#include <stdexcept>
#include <vector>

namespace rubia::rhi::vulkan
{
namespace
{

struct PipelineOwner final : rhi::PipelineResource
{
    DeviceId device = 0;
    rhi::GraphicsPipelineDesc desc;
    std::shared_ptr<const RenderPassState> pass;
    GraphicsPipeline value;

    DeviceId deviceId() const noexcept override { return device; }
    const rhi::GraphicsPipelineDesc& description() const noexcept override { return desc; }
};

const PipelineOwner& checkedPipeline(const rhi::PipelineRef& pipeline)
{
    const auto* owner = dynamic_cast<const PipelineOwner*>(pipeline.get());
    if (!owner)
    {
        throw std::invalid_argument("pipeline does not belong to the Vulkan backend");
    }
    return *owner;
}

bool isDepthFormat(Format format) noexcept
{
    return format == Format::D32Float ||
           format == Format::D32FloatS8 ||
           format == Format::D24UNormS8;
}

bool isValidSampleCount(uint32_t samples) noexcept
{
    return samples != 0 && samples <= 64 && (samples & (samples - 1)) == 0;
}

RenderPass createCompatibleRenderPass(const vulkan::Device& device,
                                      const AttachmentSignature& signature)
{
    std::vector<VkAttachmentDescription> attachments;
    std::vector<VkAttachmentReference> colorRefs;
    std::vector<VkAttachmentReference> resolveRefs;

    const auto appendAttachment = [&](Format format, uint32_t samples, VkImageLayout finalLayout)
    {
        VkAttachmentDescription attachment{};
        attachment.format = toVulkan(format);
        attachment.samples = static_cast<VkSampleCountFlagBits>(samples);
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = finalLayout;
        attachments.push_back(attachment);
        return static_cast<uint32_t>(attachments.size() - 1);
    };

    for (const auto& color : signature.colors)
    {
        const uint32_t index = appendAttachment(
            color.format,
            signature.samples,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        colorRefs.push_back({index, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
    }

    VkAttachmentReference depthRef{
        VK_ATTACHMENT_UNUSED,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    if (signature.depthStencilFormat != Format::Undefined)
    {
        depthRef.attachment = appendAttachment(
            signature.depthStencilFormat,
            signature.samples,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    }

    bool hasResolve = false;
    for (const auto& color : signature.colors)
    {
        uint32_t index = VK_ATTACHMENT_UNUSED;
        if (color.resolveFormat != Format::Undefined)
        {
            index = appendAttachment(
                color.resolveFormat,
                1,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            hasResolve = true;
        }
        resolveRefs.push_back({index, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
    }

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = static_cast<uint32_t>(colorRefs.size());
    subpass.pColorAttachments = colorRefs.data();
    subpass.pResolveAttachments = hasResolve ? resolveRefs.data() : nullptr;
    subpass.pDepthStencilAttachment =
        depthRef.attachment == VK_ATTACHMENT_UNUSED ? nullptr : &depthRef;

    VkRenderPassCreateInfo createInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    createInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    createInfo.pAttachments = attachments.data();
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    return RenderPass(device.get(), createInfo);
}

void validateTargetSignature(const rhi::GraphicsPipelineDesc& description,
                             DeviceId expectedDeviceId,
                             VkDevice expectedNativeDevice)
{
    if (!description.target)
    {
        return;
    }

    if (description.target->deviceId() != expectedDeviceId)
    {
        throw std::invalid_argument("pipeline target belongs to another device session");
    }

    const auto nativeTarget = nativePipelineTarget(description.target);
    if (nativeTarget->device() != expectedNativeDevice)
    {
        throw std::invalid_argument("pipeline target belongs to another native device");
    }

    const auto& expected = description.target->description();
    const auto& actual = description.attachments;
    if (expected.samples != actual.samples ||
        expected.depthStencilFormat != actual.depthStencilFormat ||
        expected.colors.size() != actual.colors.size())
    {
        throw std::invalid_argument("pipeline target signature differs from pipeline attachments");
    }

    for (size_t i = 0; i < actual.colors.size(); ++i)
    {
        if (expected.colors[i].format != actual.colors[i].format ||
            expected.colors[i].resolveFormat != actual.colors[i].resolveFormat)
        {
            throw std::invalid_argument(
                "pipeline target color signature differs from pipeline attachments");
        }
    }
}

void validatePushConstantRanges(const std::vector<ConstantRangeDesc>& ranges,
                                const VkPhysicalDeviceLimits& limits)
{
    VkShaderStageFlags usedStages = 0;
    for (const auto& range : ranges)
    {
        const VkShaderStageFlags visibility = toVulkanStages(range.stages);
        const bool invalidRange =
            visibility == 0 ||
            (usedStages & visibility) != 0 ||
            range.size == 0 ||
            (range.offset % 4) != 0 ||
            (range.size % 4) != 0 ||
            range.offset > limits.maxPushConstantsSize ||
            range.size > limits.maxPushConstantsSize - range.offset;
        if (invalidRange)
        {
            throw std::invalid_argument("invalid pipeline constant range");
        }
        usedStages |= visibility;
    }
}

void validateVertexLayout(const VertexLayoutDesc& layout, const VkPhysicalDeviceLimits& limits)
{
    std::set<uint32_t> bindings;
    for (const auto& binding : layout.bindings)
    {
        if (!bindings.insert(binding.binding).second ||
            binding.binding >= limits.maxVertexInputBindings ||
            binding.stride > limits.maxVertexInputBindingStride)
        {
            throw std::invalid_argument("invalid pipeline vertex binding");
        }
    }

    std::set<uint32_t> locations;
    for (const auto& attribute : layout.attributes)
    {
        if (!locations.insert(attribute.location).second ||
            bindings.count(attribute.binding) == 0 ||
            attribute.location >= limits.maxVertexInputAttributes ||
            attribute.offset > limits.maxVertexInputAttributeOffset)
        {
            throw std::invalid_argument("invalid pipeline vertex attribute");
        }
    }
}

void validateAttachmentFormats(const vulkan::Device& device, const AttachmentSignature& signature)
{
    const auto requireFormatSupport = [&](Format format,
                                          VkImageUsageFlags usage,
                                          VkFormatFeatureFlags features,
                                          uint32_t samples)
    {
        const VkFormat nativeFormat = toVulkan(format);
        static_cast<void>(device.findSupportedFormat(
            {nativeFormat},
            VK_IMAGE_TILING_OPTIMAL,
            features));

        VkImageFormatProperties imageProperties{};
        const VkResult result = vkGetPhysicalDeviceImageFormatProperties(
            device.physical(),
            nativeFormat,
            VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL,
            usage,
            0,
            &imageProperties);
        if (result != VK_SUCCESS || (imageProperties.sampleCounts & samples) == 0)
        {
            throw std::invalid_argument("pipeline attachment format/sample count is unsupported");
        }
    };

    for (const auto& color : signature.colors)
    {
        if (color.format == Format::Undefined || isDepthFormat(color.format))
        {
            throw std::invalid_argument("invalid pipeline color format");
        }

        requireFormatSupport(
            color.format,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT,
            signature.samples);

        if (color.resolveFormat != Format::Undefined)
        {
            if (signature.samples == 1 || color.resolveFormat != color.format)
            {
                throw std::invalid_argument("resolve requires multisampling and a matching format");
            }
            requireFormatSupport(
                color.resolveFormat,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT,
                1);
        }
    }

    if (signature.depthStencilFormat != Format::Undefined)
    {
        if (!isDepthFormat(signature.depthStencilFormat))
        {
            throw std::invalid_argument("invalid pipeline depth format");
        }
        requireFormatSupport(
            signature.depthStencilFormat,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT,
            signature.samples);
    }
}

} // namespace

VkPipeline nativePipeline(const rhi::PipelineRef& pipeline)
{
    return checkedPipeline(pipeline).value.get();
}

VkPipelineLayout nativePipelineLayout(const rhi::PipelineRef& pipeline)
{
    return checkedPipeline(pipeline).value.layout();
}

const RenderPassState& nativePipelinePass(const rhi::PipelineRef& pipeline)
{
    return *checkedPipeline(pipeline).pass;
}

void VulkanPipelineDevice::validateGraphicsPipeline(
    const rhi::GraphicsPipelineDesc& description) const
{
    const auto& signature = description.attachments;

    validateTargetSignature(description, deviceId(), resources_.native().get());

    if (description.shaders.empty() ||
        signature.samples != description.multisample.samples ||
        !isValidSampleCount(signature.samples))
    {
        throw std::invalid_argument(
            "pipeline requires shaders and matching valid attachment sample count");
    }

    if (!description.rasterization.discard &&
        description.colorBlend.attachments.size() != signature.colors.size())
    {
        throw std::invalid_argument("pipeline color blend slots do not match attachments");
    }

    for (const auto& shader : description.shaders)
    {
        if (!shader || shader->deviceId() != deviceId())
        {
            throw std::invalid_argument("pipeline shader belongs to another device session");
        }
    }

    for (const auto& layout : description.bindingLayouts)
    {
        if (!layout || layout->deviceId() != deviceId())
        {
            throw std::invalid_argument("pipeline layout belongs to another device session");
        }
    }

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(resources_.native().physical(), &properties);

    if (description.bindingLayouts.size() > properties.limits.maxBoundDescriptorSets)
    {
        throw std::invalid_argument("pipeline exceeds binding layout limit");
    }

    validatePushConstantRanges(description.constantRanges, properties.limits);
    validateVertexLayout(description.vertexLayout, properties.limits);
    validateAttachmentFormats(resources_.native(), signature);

    GraphicsPipeline::validateState(
        resources_.native(),
        nativeGraphicsPipelineDescription(description));
}

rhi::PipelineRef VulkanPipelineDevice::createGraphicsPipeline(
    const rhi::GraphicsPipelineDesc& description) const
{
    validateGraphicsPipeline(description);

    auto result = std::make_shared<PipelineOwner>();
    result->device = deviceId();
    result->desc = description;

    auto info = nativeGraphicsPipelineDescription(description);
    if (description.target)
    {
        info.renderPass = nativePipelineTarget(description.target);
    }
    else
    {
        info.renderPass =
            createCompatibleRenderPass(resources_.native(), description.attachments).reference();
    }

    result->pass = info.renderPass;
    result->value.create(resources_.native(), info);
    return result;
}

} // namespace rubia::rhi::vulkan
