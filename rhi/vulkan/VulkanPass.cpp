#include "VulkanPass.hpp"

#include "VulkanResourceDevice.hpp"

#include <array>
#include <stdexcept>
#include <vector>

namespace rubia::rhi::vulkan
{
namespace
{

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

VkAttachmentLoadOp toVulkanLoadOp(LoadOp op)
{
    switch (op)
    {
    case LoadOp::Clear:
        return VK_ATTACHMENT_LOAD_OP_CLEAR;
    case LoadOp::Load:
        return VK_ATTACHMENT_LOAD_OP_LOAD;
    case LoadOp::Discard:
        return VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    }
    throw std::invalid_argument("invalid attachment load operation");
}

VkAttachmentStoreOp toVulkanStoreOp(StoreOp op)
{
    switch (op)
    {
    case StoreOp::Store:
        return VK_ATTACHMENT_STORE_OP_STORE;
    case StoreOp::Discard:
        return VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    throw std::invalid_argument("invalid attachment store operation");
}

void validateAttachmentAccess(ResourceAccess access, bool isDepth, bool isBeforePass)
{
    switch (access.usage)
    {
    case AccessUsage::Undefined:
        if (isBeforePass)
        {
            return;
        }
        break;
    case AccessUsage::ColorWrite:
    case AccessUsage::Present:
        if (!isDepth)
        {
            return;
        }
        break;
    case AccessUsage::DepthReadWrite:
        if (isDepth)
        {
            return;
        }
        break;
    case AccessUsage::CopySource:
    case AccessUsage::CopyDestination:
    case AccessUsage::ShaderRead:
    case AccessUsage::ShaderReadWrite:
    case AccessUsage::HostRead:
    case AccessUsage::HostWrite:
        return;
    default:
        break;
    }

    throw std::invalid_argument("render pass attachment has an invalid texture access state");
}

std::vector<VkAttachmentDescription> buildAttachmentDescriptions(const rhi::RenderPassLayoutDesc& desc)
{
    std::vector<VkAttachmentDescription> attachments;
    attachments.reserve(desc.attachments.size());

    for (const auto& attachment : desc.attachments)
    {
        if (attachment.format == Format::Undefined || !isValidSampleCount(attachment.samples))
        {
            throw std::invalid_argument("invalid attachment format or sample count");
        }

        const bool depth = isDepthFormat(attachment.format);
        validateAttachmentAccess(attachment.before, depth, true);
        validateAttachmentAccess(attachment.after, depth, false);

        if (attachment.before.usage == AccessUsage::Undefined &&
            (attachment.load == LoadOp::Load || attachment.stencilLoad == LoadOp::Load))
        {
            throw std::invalid_argument("attachment load requires defined previous contents");
        }

        const bool usedForPresent =
            attachment.before.usage == AccessUsage::Present ||
            attachment.after.usage == AccessUsage::Present;
        if (usedForPresent && attachment.samples != 1)
        {
            throw std::invalid_argument("present attachment must be single sampled");
        }

        const auto before = toVulkanAccess(attachment.before);
        const auto after = toVulkanAccess(attachment.after);

        VkAttachmentDescription vkAttachment{};
        vkAttachment.format = toVulkan(attachment.format);
        vkAttachment.samples = static_cast<VkSampleCountFlagBits>(attachment.samples);
        vkAttachment.loadOp = toVulkanLoadOp(attachment.load);
        vkAttachment.storeOp = toVulkanStoreOp(attachment.store);
        vkAttachment.stencilLoadOp = toVulkanLoadOp(attachment.stencilLoad);
        vkAttachment.stencilStoreOp = toVulkanStoreOp(attachment.stencilStore);
        vkAttachment.initialLayout = before.layout;
        vkAttachment.finalLayout = after.layout;
        attachments.push_back(vkAttachment);
    }

    return attachments;
}

std::array<VkSubpassDependency, 2> buildSubpassDependencies(const rhi::RenderPassLayoutDesc& desc)
{
    std::array<VkSubpassDependency, 2> dependencies{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    for (size_t i = 0; i < desc.attachments.size(); ++i)
    {
        const auto& attachment = desc.attachments[i];
        const auto before = toVulkanAccess(attachment.before);
        const auto after = toVulkanAccess(attachment.after);
        const bool isDepth = static_cast<int32_t>(i) == desc.depthStencil;
        const auto during = toVulkanAccess({isDepth ? AccessUsage::DepthReadWrite : AccessUsage::ColorWrite});

        // Discard permits undefined contents, but execution still waits for prior
        // attachment use. Frame-slot/queue completion supplies external reuse safety.
        dependencies[0].srcStageMask |=
            attachment.before.usage == AccessUsage::Undefined ? during.stages : before.stages;
        dependencies[0].srcAccessMask |= before.access;
        dependencies[0].dstStageMask |= during.stages;
        dependencies[0].dstAccessMask |= during.access;

        dependencies[1].srcStageMask |= during.stages;
        dependencies[1].srcAccessMask |= during.access;
        dependencies[1].dstStageMask |= after.stages;
        dependencies[1].dstAccessMask |= after.access;
    }

    return dependencies;
}

} // namespace

RenderPass createRenderPass(const Device& device, const rhi::RenderPassLayoutDesc& desc)
{
    if (desc.attachments.empty())
    {
        throw std::invalid_argument("render pass requires an attachment in the supported subset");
    }

    const auto attachments = buildAttachmentDescriptions(desc);
    const auto isValidIndex = [&](int64_t index)
    {
        return index >= 0 && static_cast<size_t>(index) < attachments.size();
    };

    std::vector<VkAttachmentReference> colorRefs;
    std::vector<VkAttachmentReference> resolveRefs;
    std::vector<bool> used(attachments.size(), false);
    uint32_t rasterSamples = 0;

    const auto claimAttachment = [&](uint32_t index, bool expectDepth, bool isRasterized)
    {
        if (used[index] || isDepthFormat(desc.attachments[index].format) != expectDepth)
        {
            throw std::invalid_argument("attachment is reused or has the wrong format for its role");
        }
        used[index] = true;

        if (isRasterized)
        {
            const uint32_t samples = desc.attachments[index].samples;
            if (rasterSamples != 0 && samples != rasterSamples)
            {
                throw std::invalid_argument("mixed raster attachment sample counts are unsupported");
            }
            rasterSamples = samples;
        }
    };

    bool hasResolve = false;
    for (const auto& colorUse : desc.colors)
    {
        if (!isValidIndex(colorUse.attachment) ||
            (colorUse.resolve != -1 && !isValidIndex(colorUse.resolve)))
        {
            throw std::invalid_argument("render pass color attachment index out of range");
        }

        claimAttachment(colorUse.attachment, false, true);

        if (colorUse.resolve >= 0)
        {
            claimAttachment(static_cast<uint32_t>(colorUse.resolve), false, false);
            const auto& source = desc.attachments[colorUse.attachment];
            const auto& destination = desc.attachments[colorUse.resolve];
            if (source.samples == 1 || destination.samples != 1 || destination.format != source.format)
            {
                throw std::invalid_argument(
                    "resolve requires multisampled source and matching single-sample target");
            }
            hasResolve = true;
        }

        colorRefs.push_back({colorUse.attachment, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
        resolveRefs.push_back({
            colorUse.resolve < 0 ? VK_ATTACHMENT_UNUSED : static_cast<uint32_t>(colorUse.resolve),
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
    }

    if (desc.depthStencil != -1 && !isValidIndex(desc.depthStencil))
    {
        throw std::invalid_argument("render pass depth attachment index out of range");
    }
    if (desc.depthStencil >= 0)
    {
        claimAttachment(static_cast<uint32_t>(desc.depthStencil), true, true);
    }

    for (bool referenced : used)
    {
        if (!referenced)
        {
            throw std::invalid_argument("unused attachments are outside the supported pass subset");
        }
    }

    VkAttachmentReference depthRef{
        static_cast<uint32_t>(desc.depthStencil),
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = static_cast<uint32_t>(colorRefs.size());
    subpass.pColorAttachments = colorRefs.data();
    subpass.pResolveAttachments = hasResolve ? resolveRefs.data() : nullptr;
    subpass.pDepthStencilAttachment = desc.depthStencil >= 0 ? &depthRef : nullptr;

    const auto dependencies = buildSubpassDependencies(desc);

    VkRenderPassCreateInfo createInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    createInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    createInfo.pAttachments = attachments.data();
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    createInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
    createInfo.pDependencies = dependencies.data();
    return RenderPass(device.get(), createInfo);
}

} // namespace rubia::rhi::vulkan
