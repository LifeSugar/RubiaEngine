#include "pipeline/PipelineKey.hpp"

#include "pipeline/PipelineKeyData.hpp"

#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <type_traits>

namespace rubia::render
{
namespace
{

constexpr uint32_t kPipelineKeyVersion = 2;
constexpr uint64_t kFnv1aOffsetBasis = 14695981039346656037ull;
constexpr uint64_t kFnv1aPrime = 1099511628211ull;

using DynamicStatePredicate = bool (*)(const std::vector<rhi::DynamicState>&, rhi::DynamicState);

bool hasDynamicState(const std::vector<rhi::DynamicState>& sortedStates, rhi::DynamicState state)
{
    return std::binary_search(sortedStates.begin(), sortedStates.end(), state);
}

void appendAttachments(detail::PipelineKeyData& key, const rhi::GraphicsPipelineDesc& info)
{
    key.count(info.attachments.colors.size());
    for (const auto& color : info.attachments.colors)
    {
        key.add(color.format);
        key.add(color.resolveFormat);
    }

    key.add(info.attachments.depthStencilFormat);
    key.add(info.attachments.samples);
    key.add(static_cast<bool>(info.target));
    if (info.target)
    {
        key.append(info.target->compatibilityKey());
    }
}

void appendShaders(detail::PipelineKeyData& key, const rhi::GraphicsPipelineDesc& info)
{
    auto shaders = info.shaders;
    for (const auto& shader : shaders)
    {
        if (!shader)
        {
            throw std::invalid_argument("pipeline key requires shader snapshots");
        }
    }

    std::sort(shaders.begin(), shaders.end(), [](const auto& a, const auto& b)
    {
        return a->code().stage < b->code().stage;
    });

    key.count(shaders.size());
    for (const auto& shader : shaders)
    {
        const auto& code = shader->code();
        const auto& artifact = code.artifact;
        key.add(code.stage);
        key.string(code.entryPoint);
        key.add(artifact.target.backend);
        key.add(artifact.format);
        key.string(artifact.target.profile);
        key.string(artifact.nativeEntryPoint);
        const auto& map = artifact.bindingMap;
        key.add(map.pushConstantBuffer.has_value());
        if (map.pushConstantBuffer) key.add(*map.pushConstantBuffer);
        key.count(map.resources.size());
        for (const auto& slot : map.resources)
        {
            key.add(slot.set);
            key.add(slot.binding);
            key.add(slot.kind);
            key.add(slot.index);
        }
        key.bytes(artifact.bytes.data(), artifact.bytes.size());
    }
}

void appendSpecializations(detail::PipelineKeyData& key, const rhi::GraphicsPipelineDesc& info)
{
    auto specializations = info.specializations;
    std::sort(specializations.begin(), specializations.end(), [](const auto& a, const auto& b)
    {
        return std::tie(a.stage, a.id) < std::tie(b.stage, b.id);
    });

    key.count(specializations.size());
    for (const auto& constant : specializations)
    {
        key.add(constant.stage);
        key.add(constant.id);
        std::visit([&](auto value)
        {
            if constexpr (std::is_same_v<decltype(value), std::vector<std::byte>>)
            {
                key.bytes(value.data(), value.size());
            }
            else if constexpr (std::is_same_v<decltype(value), bool>)
            {
                const uint32_t stored = value ? 1u : 0u;
                key.bytes(&stored, sizeof(stored));
            }
            else
            {
                key.bytes(&value, sizeof(value));
            }
        }, constant.value);
    }
}

void appendBindingLayouts(detail::PipelineKeyData& key, const rhi::GraphicsPipelineDesc& info)
{
    key.count(info.bindingLayouts.size());
    for (const auto& layout : info.bindingLayouts)
    {
        if (!layout)
        {
            throw std::invalid_argument("pipeline key requires binding layout snapshots");
        }

        auto bindings = layout->description().bindings;
        std::sort(bindings.begin(), bindings.end(), [](const auto& a, const auto& b)
        {
            return a.binding < b.binding;
        });

        key.count(bindings.size());
        for (const auto& binding : bindings)
        {
            key.add(binding.binding);
            key.add(binding.type);
            key.add(binding.count);
            key.add(binding.stages);
        }
    }
}

void appendConstantRanges(detail::PipelineKeyData& key, const rhi::GraphicsPipelineDesc& info)
{
    auto ranges = info.constantRanges;
    std::sort(ranges.begin(), ranges.end(), [](const auto& a, const auto& b)
    {
        return std::tie(a.offset, a.size, a.stages) < std::tie(b.offset, b.size, b.stages);
    });

    key.count(ranges.size());
    for (const auto& range : ranges)
    {
        key.add(range.stages);
        key.add(range.offset);
        key.add(range.size);
    }
}

void appendVertexLayout(detail::PipelineKeyData& key, const rhi::VertexLayoutDesc& vertexLayout)
{
    auto bindings = vertexLayout.bindings;
    std::sort(bindings.begin(), bindings.end(), [](const auto& a, const auto& b)
    {
        return a.binding < b.binding;
    });

    key.count(bindings.size());
    for (const auto& binding : bindings)
    {
        key.add(binding.binding);
        key.add(binding.stride);
        key.add(binding.rate);
    }

    auto attributes = vertexLayout.attributes;
    std::sort(attributes.begin(), attributes.end(), [](const auto& a, const auto& b)
    {
        return a.location < b.location;
    });

    key.count(attributes.size());
    for (const auto& attribute : attributes)
    {
        key.add(attribute.location);
        key.add(attribute.binding);
        key.add(attribute.format);
        key.add(attribute.offset);
    }
}

void appendRasterization(detail::PipelineKeyData& key,
                         const rhi::RasterizationDesc& raster,
                         const std::vector<rhi::DynamicState>& dynamics)
{
    key.add(raster.depthClamp);
    key.add(raster.discard);
    key.add(raster.polygonMode);
    key.add(raster.cullMode);
    key.add(raster.frontFace);
    key.add(raster.depthBias);

    if (!hasDynamicState(dynamics, rhi::DynamicState::DepthBias))
    {
        key.real(raster.depthBiasConstant);
        key.real(raster.depthBiasClamp);
        key.real(raster.depthBiasSlope);
    }
    if (!hasDynamicState(dynamics, rhi::DynamicState::LineWidth))
    {
        key.real(raster.lineWidth);
    }
}

void appendStencilFace(detail::PipelineKeyData& key,
                       const rhi::StencilFaceDesc& face,
                       const std::vector<rhi::DynamicState>& dynamics)
{
    key.add(face.fail);
    key.add(face.pass);
    key.add(face.depthFail);
    key.add(face.compare);

    if (!hasDynamicState(dynamics, rhi::DynamicState::StencilCompareMask))
    {
        key.add(face.compareMask);
    }
    if (!hasDynamicState(dynamics, rhi::DynamicState::StencilWriteMask))
    {
        key.add(face.writeMask);
    }
    if (!hasDynamicState(dynamics, rhi::DynamicState::StencilReference))
    {
        key.add(face.reference);
    }
}

void appendDepthStencil(detail::PipelineKeyData& key,
                        const rhi::DepthStencilDesc& depth,
                        const std::vector<rhi::DynamicState>& dynamics)
{
    key.add(depth.depthTest);
    key.add(depth.depthWrite);
    key.add(depth.depthCompare);
    key.add(depth.depthBounds);
    key.add(depth.stencilTest);

    appendStencilFace(key, depth.front, dynamics);
    appendStencilFace(key, depth.back, dynamics);

    if (!hasDynamicState(dynamics, rhi::DynamicState::DepthBounds))
    {
        key.real(depth.minDepthBounds);
        key.real(depth.maxDepthBounds);
    }
}

void appendMultisample(detail::PipelineKeyData& key, const rhi::MultisampleDesc& samples)
{
    key.add(samples.samples);
    key.add(samples.sampleShading);
    key.real(samples.minSampleShading);
    key.add(samples.alphaToCoverage);
    key.add(samples.alphaToOne);

    const bool validSampleCount =
        samples.samples != 0 &&
        samples.samples <= 64 &&
        (samples.samples & (samples.samples - 1)) == 0;
    const uint32_t maskWordCount = (samples.samples + 31) / 32;
    const bool validMaskCount =
        samples.sampleMask.empty() || samples.sampleMask.size() == maskWordCount;
    if (!validSampleCount || !validMaskCount)
    {
        throw std::invalid_argument("invalid sample count/mask in pipeline key");
    }

    for (uint32_t i = 0; i < maskWordCount; ++i)
    {
        uint32_t mask = samples.sampleMask.empty() ? ~0u : samples.sampleMask[i];
        if (samples.samples < 32)
        {
            mask &= (1u << samples.samples) - 1;
        }
        key.add(mask);
    }
}

void appendColorBlend(detail::PipelineKeyData& key,
                      const rhi::ColorBlendStateDesc& colorBlend,
                      const std::vector<rhi::DynamicState>& dynamics)
{
    key.add(colorBlend.logicOpEnabled);
    key.add(colorBlend.logicOp);
    key.count(colorBlend.attachments.size());

    for (const auto& attachment : colorBlend.attachments)
    {
        const auto& blend = attachment.blend;
        key.add(blend.enabled);
        key.add(blend.sourceColor);
        key.add(blend.destinationColor);
        key.add(blend.colorOperation);
        key.add(blend.sourceAlpha);
        key.add(blend.destinationAlpha);
        key.add(blend.alphaOperation);
        key.add(attachment.writeMask);
    }

    if (!hasDynamicState(dynamics, rhi::DynamicState::BlendConstants))
    {
        for (float value : colorBlend.constants)
        {
            key.real(value);
        }
    }
}

void appendViewportState(detail::PipelineKeyData& key,
                         const rhi::ViewportStateDesc& viewportState,
                         const std::vector<rhi::DynamicState>& dynamics)
{
    key.count(viewportState.viewports.size());
    if (!hasDynamicState(dynamics, rhi::DynamicState::Viewport))
    {
        for (const auto& viewport : viewportState.viewports)
        {
            key.real(viewport.x);
            key.real(viewport.y);
            key.real(viewport.width);
            key.real(viewport.height);
            key.real(viewport.minDepth);
            key.real(viewport.maxDepth);
        }
    }

    key.count(viewportState.scissors.size());
    if (!hasDynamicState(dynamics, rhi::DynamicState::Scissor))
    {
        for (const auto& scissor : viewportState.scissors)
        {
            key.add(scissor.x);
            key.add(scissor.y);
            key.add(scissor.width);
            key.add(scissor.height);
        }
    }
}

size_t hashWords(const std::vector<uint32_t>& words) noexcept
{
    uint64_t hash = kFnv1aOffsetBasis;
    for (uint32_t word : words)
    {
        hash ^= word;
        hash *= kFnv1aPrime;
    }
    return static_cast<size_t>(hash);
}

} // namespace

PipelineKey PipelineKey::from(const rhi::GraphicsPipelineDesc& info)
{
    detail::PipelineKeyData key;
    key.add(kPipelineKeyVersion);

    appendAttachments(key, info);
    appendShaders(key, info);
    appendSpecializations(key, info);
    appendBindingLayouts(key, info);
    appendConstantRanges(key, info);
    appendVertexLayout(key, info.vertexLayout);

    auto dynamics = info.dynamicStates;
    std::sort(dynamics.begin(), dynamics.end());
    key.count(dynamics.size());
    for (auto dynamic : dynamics)
    {
        key.add(dynamic);
    }

    key.add(info.inputAssembly.topology);
    key.add(info.inputAssembly.primitiveRestart);

    appendRasterization(key, info.rasterization, dynamics);
    appendDepthStencil(key, info.depthStencil, dynamics);
    appendMultisample(key, info.multisample);
    appendColorBlend(key, info.colorBlend, dynamics);
    appendViewportState(key, info.viewport, dynamics);

    PipelineKey result;
    result.words_ = std::move(key.words);
    result.hash_ = hashWords(result.words_);
    return result;
}

} // namespace rubia::render
