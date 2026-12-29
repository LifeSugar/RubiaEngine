#include "shader/SlangMetalBindings.hpp"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <tuple>

namespace rubia::importer::shader::detail
{
using Category = slang::ParameterCategory;

slang::VariableLayoutReflection* logicalParameter(slang::ProgramLayout* logical,
                                                  slang::VariableLayoutReflection* native)
{
    const auto declaration = native->getVariable();
    for (unsigned i = 0; i < logical->getParameterCount(); ++i)
    {
        auto candidate = logical->getParameterByIndex(i);
        if (declaration && candidate->getVariable() == declaration)
            return candidate;
    }
    throw std::runtime_error("Slang: cannot match Metal parameter to its logical declaration");
}

bool reflectMetalBinding(slang::VariableLayoutReflection* logical,
                         slang::VariableLayoutReflection* native,
                         slang::IMetadata& metadata, ShaderBindingMap& map)
{
    if (logical->getCategory() == Category::SpecializationConstant)
        return true;
    const bool push = logical->getCategory() == Category::PushConstantBuffer;
    if (!push && logical->getCategory() != Category::DescriptorTableSlot)
        throw std::invalid_argument("Slang: unsupported logical resource category for Metal");

    // StructuredBuffer may also report a zero-sized texture category. Querying
    // usage for that category can pick up an unrelated texture at index zero.
    Category category = Category::None;
    for (unsigned i = 0; i < native->getCategoryCount(); ++i)
    {
        auto candidate = native->getCategoryByIndex(i);
        // register(bN) can carry an additional descriptor-table annotation.
        if (candidate == Category::DescriptorTableSlot) continue;
        auto count = native->getTypeLayout()->getSize(candidate);
        if (!count) continue;
        if (count != 1 || category != Category::None)
            throw std::invalid_argument("Slang: Metal resource arrays and multi-slot parameters are unsupported");
        category = candidate;
    }
    ShaderSlotKind kind;
    switch (category)
    {
    case Category::MetalBuffer: kind = ShaderSlotKind::Buffer; break;
    case Category::MetalTexture: kind = ShaderSlotKind::Texture; break;
    case Category::SamplerState: kind = ShaderSlotKind::Sampler; break;
    default: throw std::invalid_argument("Slang: unsupported Metal resource category");
    }
    const auto offset = native->getOffset(category);
    if (offset >= UINT32_MAX || native->getBindingSpace(category) != 0)
        throw std::invalid_argument("Slang: invalid Metal resource location");
    const auto index = static_cast<uint32_t>(offset);
    bool used = false;
    if (SLANG_FAILED(metadata.isParameterLocationUsed(
            static_cast<SlangParameterCategory>(category), 0, index, used)))
        throw std::runtime_error("Slang: cannot query Metal parameter usage");
    if (!used) return false;

    if (kind == ShaderSlotKind::Buffer && map.pushConstantBuffer == index)
        throw std::invalid_argument("Slang: Metal buffer overlaps push constants");
    for (const auto& existing : map.resources)
    {
        if (existing.kind == kind && existing.index == index)
            throw std::invalid_argument("Slang: duplicate Metal resource slot");
        if (!push && existing.set == logical->getBindingSpace() &&
            existing.binding == logical->getBindingIndex())
            throw std::invalid_argument("Slang: duplicate logical resource binding");
    }
    if (push)
    {
        if (kind != ShaderSlotKind::Buffer || map.pushConstantBuffer)
            throw std::invalid_argument("Slang: invalid Metal push constant binding");
        map.pushConstantBuffer = index;
    }
    else
        map.resources.push_back({logical->getBindingSpace(), logical->getBindingIndex(), kind, index});
    return true;
}

void finalizeMetalArtifact(ShaderArtifact& artifact, asset::ShaderStage stage)
{
    auto& resources = artifact.bindingMap.resources;
    std::sort(resources.begin(), resources.end(), [](const auto& a, const auto& b) {
        return std::tie(a.set, a.binding) < std::tie(b.set, b.binding);
    });

    // Slang reflection retains the source name even when MSL renames 'main'.
    // slangc emits a single [[stage]] declaration per compilation.
    const std::string_view source(reinterpret_cast<const char*>(artifact.bytes.data()), artifact.bytes.size());
    const std::string_view marker = stage == asset::ShaderStage::Vertex ? "[[vertex]]" :
        stage == asset::ShaderStage::Fragment ? "[[fragment]]" : "[[kernel]]";
    // Ignore markers in quoted #line paths, including user-supplied filenames.
    auto declaration = source.find(marker);
    while (declaration != source.npos && declaration != 0 && source[declaration - 1] != '\n')
        declaration = source.find(marker, declaration + marker.size());
    const auto open = source.find('(', declaration);
    if (open == source.npos)
        throw std::runtime_error("Slang: missing Metal entry point declaration");
    const auto end = source.find_last_not_of(" \t\r\n", open - 1);
    const auto start = source.find_last_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", end);
    if (start == source.npos || start < declaration + marker.size() || start == end)
        throw std::runtime_error("Slang: invalid Metal entry point name");
    artifact.nativeEntryPoint = source.substr(start + 1, end - start);
}
}
