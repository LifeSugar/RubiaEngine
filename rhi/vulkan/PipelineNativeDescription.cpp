#include "PipelineNativeDescription.hpp"

#include "PipelineConversions.hpp"
#include "SpirvCode.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace rubia::rhi::vulkan
{
namespace
{

struct NativeTarget final : rhi::PipelineTargetResource
{
    DeviceId device = 0;
    std::shared_ptr<const RenderPassState> pass;

    DeviceId deviceId() const noexcept override { return device; }
    const AttachmentSignature& description() const noexcept override { return *pass->attachmentSignature(); }
    const std::vector<uint32_t>& compatibilityKey() const noexcept override { return pass->compatibilityKey(); }
};

rhi::ShaderStageMask fromVulkanStages(VkShaderStageFlags value)
{
    constexpr VkShaderStageFlags kKnownStages =
        VK_SHADER_STAGE_VERTEX_BIT |
        VK_SHADER_STAGE_FRAGMENT_BIT |
        VK_SHADER_STAGE_COMPUTE_BIT;
    if ((value & ~kKnownStages) != 0)
    {
        throw std::invalid_argument("shader visibility is outside the RHI subset");
    }

    rhi::ShaderStageMask result = 0;
    if (value & VK_SHADER_STAGE_VERTEX_BIT)
    {
        result |= rhi::shaderStageMask(rhi::ShaderStage::Vertex);
    }
    if (value & VK_SHADER_STAGE_FRAGMENT_BIT)
    {
        result |= rhi::shaderStageMask(rhi::ShaderStage::Fragment);
    }
    if (value & VK_SHADER_STAGE_COMPUTE_BIT)
    {
        result |= rhi::shaderStageMask(rhi::ShaderStage::Compute);
    }
    return result;
}

VkStencilOpState toNativeStencil(const rhi::StencilFaceDesc& desc)
{
    using pipeline_detail::toNative;
    return {
        toNative(desc.fail),
        toNative(desc.pass),
        toNative(desc.depthFail),
        toNative(desc.compare),
        desc.compareMask,
        desc.writeMask,
        desc.reference};
}

rhi::StencilFaceDesc fromNativeStencil(const VkStencilOpState& state)
{
    using namespace pipeline_detail;
    return {
        fromNativeStencilOp(state.failOp),
        fromNativeStencilOp(state.passOp),
        fromNativeStencilOp(state.depthFailOp),
        fromNativeCompareOp(state.compareOp),
        state.compareMask,
        state.writeMask,
        state.reference};
}

} // namespace

std::shared_ptr<const RenderPassState> nativePipelineTarget(const rhi::PipelineTargetRef& target)
{
    const auto* native = dynamic_cast<const NativeTarget*>(target.get());
    if (!native)
    {
        throw std::invalid_argument("pipeline target does not belong to Vulkan");
    }
    return native->pass;
}

void applySpecializations(GraphicsPipeline::CreateInfo& destination,
                          const std::vector<rhi::SpecializationConstant>& constants)
{
    destination.specializations.clear();

    for (const auto& constant : constants)
    {
        const auto stage = static_cast<VkShaderStageFlagBits>(
            toVulkanStages(rhi::shaderStageMask(constant.stage)));

        auto stageSpec = std::find_if(
            destination.specializations.begin(),
            destination.specializations.end(),
            [&](const auto& existing) { return existing.stage == stage; });
        if (stageSpec == destination.specializations.end())
        {
            destination.specializations.push_back({stage, {}, {}});
            stageSpec = destination.specializations.end() - 1;
        }

        const auto appendBytes = [&](const void* data, size_t size)
        {
            const size_t offset = stageSpec->data.size();
            if (size == 0 ||
                offset > std::numeric_limits<uint32_t>::max() ||
                size > std::numeric_limits<uint32_t>::max() - offset)
            {
                throw std::invalid_argument("invalid specialization value size");
            }

            stageSpec->entries.push_back({constant.id, static_cast<uint32_t>(offset), size});
            stageSpec->data.resize(offset + size);
            std::memcpy(stageSpec->data.data() + offset, data, size);
        };

        std::visit([&](const auto& value)
        {
            using Value = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<Value, std::vector<std::byte>>)
            {
                appendBytes(value.data(), value.size());
            }
            else if constexpr (std::is_same_v<Value, bool>)
            {
                const VkBool32 stored = value ? VK_TRUE : VK_FALSE;
                appendBytes(&stored, sizeof(stored));
            }
            else
            {
                appendBytes(&value, sizeof(value));
            }
        }, constant.value);
    }
}

GraphicsPipeline::CreateInfo nativeGraphicsPipelineDescription(
    const rhi::GraphicsPipelineDesc& desc)
{
    using pipeline_detail::toNative;

    GraphicsPipeline::CreateInfo result;
    result.shaders = desc.shaders;

    for (const auto& layout : desc.bindingLayouts)
    {
        result.descriptorSetLayouts.push_back(nativeBindingLayout(layout));
    }
    for (const auto& range : desc.constantRanges)
    {
        result.pushConstantRanges.push_back({toVulkanStages(range.stages), range.offset, range.size});
    }

    applySpecializations(result, desc.specializations);

    for (const auto& binding : desc.vertexLayout.bindings)
    {
        result.vertexBindings.push_back({binding.binding, binding.stride, toNative(binding.rate)});
    }
    for (const auto& attribute : desc.vertexLayout.attributes)
    {
        result.vertexAttributes.push_back({
            attribute.location,
            attribute.binding,
            toNative(attribute.format),
            attribute.offset});
    }

    result.inputAssembly = {
        toNative(desc.inputAssembly.topology),
        desc.inputAssembly.primitiveRestart};

    const auto& raster = desc.rasterization;
    result.rasterization = {
        raster.depthClamp,
        raster.discard,
        toNative(raster.polygonMode),
        toNative(raster.cullMode),
        toNative(raster.frontFace),
        raster.depthBias,
        raster.depthBiasConstant,
        raster.depthBiasClamp,
        raster.depthBiasSlope,
        raster.lineWidth};

    const auto& depth = desc.depthStencil;
    result.depthStencil = {
        depth.depthTest,
        depth.depthWrite,
        toNative(depth.depthCompare),
        depth.depthBounds,
        depth.stencilTest,
        toNativeStencil(depth.front),
        toNativeStencil(depth.back),
        depth.minDepthBounds,
        depth.maxDepthBounds};

    const auto& multisample = desc.multisample;
    result.multisample = {
        static_cast<VkSampleCountFlagBits>(multisample.samples),
        multisample.sampleShading,
        multisample.minSampleShading,
        multisample.sampleMask,
        multisample.alphaToCoverage,
        multisample.alphaToOne};

    result.colorBlend.logicOpEnable = desc.colorBlend.logicOpEnabled;
    result.colorBlend.logicOp = toNative(desc.colorBlend.logicOp);
    result.colorBlend.constants = desc.colorBlend.constants;
    result.colorBlend.attachments.clear();
    for (const auto& attachment : desc.colorBlend.attachments)
    {
        const auto& blend = attachment.blend;
        result.colorBlend.attachments.push_back({
            blend.enabled,
            toNative(blend.sourceColor),
            toNative(blend.destinationColor),
            toNative(blend.colorOperation),
            toNative(blend.sourceAlpha),
            toNative(blend.destinationAlpha),
            toNative(blend.alphaOperation),
            attachment.writeMask});
    }

    result.viewport.viewports.clear();
    result.viewport.scissors.clear();
    result.dynamicStates.clear();

    for (const auto& viewport : desc.viewport.viewports)
    {
        result.viewport.viewports.push_back({
            viewport.x,
            viewport.y,
            viewport.width,
            viewport.height,
            viewport.minDepth,
            viewport.maxDepth});
    }
    for (const auto& scissor : desc.viewport.scissors)
    {
        result.viewport.scissors.push_back({
            {scissor.x, scissor.y},
            {scissor.width, scissor.height}});
    }
    for (auto dynamic : desc.dynamicStates)
    {
        result.dynamicStates.push_back(toNative(dynamic));
    }

    return result;
}

rhi::GraphicsPipelineDesc describeGraphicsPipeline(const GraphicsPipeline::CreateInfo& info,
                                                   const VulkanResourceDevice& device)
{
    using namespace pipeline_detail;

    GraphicsPipeline::validate(device.native(), info);
    if (info.subpass != 0 || !info.renderPass->attachmentSignature())
    {
        throw std::invalid_argument("native render pass is outside the RHI single-subpass subset");
    }

    rhi::GraphicsPipelineDesc result;
    result.attachments = *info.renderPass->attachmentSignature();

    auto target = std::make_shared<NativeTarget>();
    target->device = device.id();
    target->pass = info.renderPass;
    result.target = std::move(target);

    result.shaders = info.shaders;
    if (result.shaders.empty())
    {
        result.shaders.push_back(device.createShader({
            rhi::ShaderStage::Vertex,
            info.vertexEntryPoint,
            spirvArtifact(info.vertexShaderSpirv)}));
        if (!info.fragmentShaderSpirv.empty())
        {
            result.shaders.push_back(device.createShader({
                rhi::ShaderStage::Fragment,
                info.fragmentEntryPoint,
                spirvArtifact(info.fragmentShaderSpirv)}));
        }
    }

    for (const auto& layout : info.descriptorSetLayouts)
    {
        result.bindingLayouts.push_back(borrowBindingLayout(device, layout));
    }
    for (const auto& range : info.pushConstantRanges)
    {
        result.constantRanges.push_back({fromVulkanStages(range.stageFlags), range.offset, range.size});
    }

    for (const auto& specialization : info.specializations)
    {
        for (const auto& entry : specialization.entries)
        {
            std::vector<std::byte> bytes(entry.size);
            std::memcpy(bytes.data(), specialization.data.data() + entry.offset, entry.size);
            const auto stage = specialization.stage == VK_SHADER_STAGE_VERTEX_BIT
                ? rhi::ShaderStage::Vertex
                : rhi::ShaderStage::Fragment;
            result.specializations.push_back({stage, entry.constantID, std::move(bytes)});
        }
    }

    for (const auto& binding : info.vertexBindings)
    {
        result.vertexLayout.bindings.push_back({
            binding.binding,
            binding.stride,
            fromNativeVertexInputRate(binding.inputRate)});
    }
    for (const auto& attribute : info.vertexAttributes)
    {
        result.vertexLayout.attributes.push_back({
            attribute.location,
            attribute.binding,
            fromNativeVertexFormat(attribute.format),
            attribute.offset});
    }

    result.inputAssembly = {
        fromNativePrimitiveTopology(info.inputAssembly.topology),
        info.inputAssembly.primitiveRestartEnable != 0};

    const auto& raster = info.rasterization;
    result.rasterization = {
        raster.depthClampEnable != 0,
        raster.rasterizerDiscardEnable != 0,
        fromNativePolygonMode(raster.polygonMode),
        fromNativeCullMode(raster.cullMode),
        fromNativeFrontFace(raster.frontFace),
        raster.depthBiasEnable != 0,
        raster.depthBiasConstantFactor,
        raster.depthBiasClamp,
        raster.depthBiasSlopeFactor,
        raster.lineWidth};

    const auto& depth = info.depthStencil;
    result.depthStencil = {
        depth.depthTestEnable != 0,
        depth.depthWriteEnable != 0,
        fromNativeCompareOp(depth.depthCompareOp),
        depth.depthBoundsTestEnable != 0,
        depth.stencilTestEnable != 0,
        fromNativeStencil(depth.front),
        fromNativeStencil(depth.back),
        depth.minDepthBounds,
        depth.maxDepthBounds};

    const auto& multisample = info.multisample;
    result.multisample = {
        static_cast<uint32_t>(multisample.samples),
        multisample.sampleShadingEnable != 0,
        multisample.minSampleShading,
        multisample.sampleMask,
        multisample.alphaToCoverageEnable != 0,
        multisample.alphaToOneEnable != 0};

    result.colorBlend.logicOpEnabled = info.colorBlend.logicOpEnable != 0;
    result.colorBlend.logicOp = fromNativeLogicOp(info.colorBlend.logicOp);
    result.colorBlend.constants = info.colorBlend.constants;
    result.colorBlend.attachments.clear();
    for (const auto& attachment : info.colorBlend.attachments)
    {
        result.colorBlend.attachments.push_back({
            {
                attachment.blendEnable != 0,
                fromNativeBlendFactor(attachment.srcColorBlendFactor),
                fromNativeBlendFactor(attachment.dstColorBlendFactor),
                fromNativeBlendOp(attachment.colorBlendOp),
                fromNativeBlendFactor(attachment.srcAlphaBlendFactor),
                fromNativeBlendFactor(attachment.dstAlphaBlendFactor),
                fromNativeBlendOp(attachment.alphaBlendOp)
            },
            attachment.colorWriteMask});
    }

    result.viewport.viewports.clear();
    result.viewport.scissors.clear();
    result.dynamicStates.clear();

    for (const auto& viewport : info.viewport.viewports)
    {
        result.viewport.viewports.push_back({
            viewport.x,
            viewport.y,
            viewport.width,
            viewport.height,
            viewport.minDepth,
            viewport.maxDepth});
    }
    for (const auto& scissor : info.viewport.scissors)
    {
        result.viewport.scissors.push_back({
            scissor.offset.x,
            scissor.offset.y,
            scissor.extent.width,
            scissor.extent.height});
    }
    for (auto state : info.dynamicStates)
    {
        result.dynamicStates.push_back(fromNativeDynamicState(state));
    }

    return result;
}

} // namespace rubia::rhi::vulkan
