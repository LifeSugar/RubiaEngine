#pragma once

#include "rhi/PipelineTypes.hpp"
#include "rubia/ShaderArtifact.hpp"

#include <map>
#include <set>
#include <stdexcept>

namespace rubia::rhi::metal
{
// Built once per graphics pipeline. A logical resource may have different
// indices in the two stages, or be absent from one after optimization.
struct MetalBindingLayout
{
    struct Slots
    {
        ShaderSlotKind kind;
        std::optional<uint32_t> vertex;
        std::optional<uint32_t> fragment;
    };
    std::map<std::pair<uint32_t, uint32_t>, Slots> resources;
    Slots constants{ShaderSlotKind::Buffer, {}, {}};
    std::map<uint32_t, uint32_t> vertexBuffers;
};

inline MetalBindingLayout makeBindingLayout(const ShaderBindingMap& vertex,
                                            const ShaderBindingMap& fragment,
                                            const VertexLayoutDesc& layout,
                                            uint32_t bufferSlotCount)
{
    MetalBindingLayout result;
    const auto addStage = [&](const ShaderBindingMap& map, bool isVertex) {
        std::set<std::pair<ShaderSlotKind, uint32_t>> occupied;
        const auto reserve = [&](ShaderSlotKind kind, uint32_t index) {
            if (kind == ShaderSlotKind::Buffer && index >= bufferSlotCount)
                throw std::invalid_argument("Metal buffer index exceeds device limit");
            if (!occupied.emplace(kind, index).second)
                throw std::invalid_argument("duplicate Metal slot in shader stage");
        };
        if (map.pushConstantBuffer)
            reserve(ShaderSlotKind::Buffer, *map.pushConstantBuffer);
        for (const auto& binding : map.resources)
        {
            reserve(binding.kind, binding.index);
            auto it = result.resources.try_emplace(
                std::make_pair(binding.set, binding.binding),
                MetalBindingLayout::Slots{binding.kind, {}, {}}).first;
            auto& slots = it->second;
            auto& index = isVertex ? slots.vertex : slots.fragment;
            if (slots.kind != binding.kind || index)
                throw std::invalid_argument("incompatible Metal mapping for logical binding");
            index = binding.index;
        }
        return occupied;
    };
    result.constants.vertex = vertex.pushConstantBuffer;
    result.constants.fragment = fragment.pushConstantBuffer;
    const auto occupied = addStage(vertex, true);
    addStage(fragment, false);

    // Stream bindings and vertex-stage shader buffers share the same namespace.
    // Allocate in logical order so equivalent vertex layouts have the same map.
    for (const auto& stream : layout.bindings)
        if (!result.vertexBuffers.emplace(stream.binding, 0).second)
            throw std::invalid_argument("duplicate vertex stream");
    uint32_t next = 0;
    for (auto& stream : result.vertexBuffers)
    {
        while (next < bufferSlotCount && occupied.count({ShaderSlotKind::Buffer, next}))
            ++next;
        if (next == bufferSlotCount)
            throw std::invalid_argument("no Metal buffer slot for vertex stream");
        stream.second = next++;
    }
    return result;
}
}
