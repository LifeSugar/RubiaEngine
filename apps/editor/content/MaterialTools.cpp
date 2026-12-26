#include "content/MaterialTools.hpp"
#include <algorithm>
#include <cstring>
#include <type_traits>
#include <stdexcept>
namespace rubia::editor
{
namespace
{
asset::MaterialValue initialValue(const asset::MaterialParameterDesc& parameter)
{
    switch (parameter.type)
    {
    case asset::MaterialValueType::Float:
        return parameter.name == "roughnessFactor" ? 1.0f : 0.0f;
    case asset::MaterialValueType::Float2:
        return math::Vec2(0.0f);
    case asset::MaterialValueType::Float3:
        return math::Vec3(0.0f);
    case asset::MaterialValueType::Float4:
        return math::Vec4(1.0f);
    case asset::MaterialValueType::Matrix4:
        return math::Mat4(1.0f);
    case asset::MaterialValueType::Int:
        return int32_t{0};
    case asset::MaterialValueType::UInt:
        return uint32_t{0};
    case asset::MaterialValueType::Bool:
        return false;
    }
    return 0.0f;
}

} // namespace

std::vector<asset::MaterialTextureSlotMetadata>
suggestSamplers(const asset::ShaderProgramAsset& program)
{
    std::vector<asset::MaterialTextureSlotMetadata> result;
    const auto& bindings = program.interface().bindings;
    for (const auto& binding : bindings)
    {
        if (binding.set != 1 || binding.type != asset::ShaderResourceType::SampledImage ||
            binding.names.empty())
        {
            continue;
        }
        asset::MaterialTextureSlotMetadata slot;
        slot.name = slot.imageResource = binding.names.front();
        auto expected = slot.name;
        const auto suffix = expected.rfind("Texture");
        if (suffix != std::string::npos && suffix + 7 == expected.size())
        {
            expected.replace(suffix, 7, "Sampler");
        }
        for (const auto& sampler : bindings)
        {
            if (sampler.set == 1 && sampler.type == asset::ShaderResourceType::Sampler &&
                std::find(sampler.names.begin(), sampler.names.end(), expected) !=
                    sampler.names.end())
            {
                slot.samplerResource = expected;
            }
        }
        result.push_back(std::move(slot));
    }

    return result;
}
asset::MaterialAsset::CreateInfo materialFields(const asset::AssetManager& assets,
                                                asset::MaterialTemplateAssetHandle schema,
                                                asset::MaterialAssetHandle existing)
{
    const auto& layout = assets.materialTemplate(schema);
    asset::MaterialAsset::CreateInfo info;
    info.materialTemplate = schema;
    info.name = "Material";
    const auto* data = existing ? &assets.material(existing) : nullptr;
    if (data)
    {
        if (schema != data->materialTemplate())
            throw std::invalid_argument("Material layout mismatch");
        info.name = data->name();
        info.renderState = data->renderState();
    }
    for (const auto& desc : layout.parameters())
    {
        auto value = initialValue(desc);
        if (data)
            std::visit(
                [&](auto& item)
                {
                    const auto* src = data->parameterData().data() + desc.byteOffset;
                    if constexpr (std::is_same_v<std::decay_t<decltype(item)>, bool>)
                    {
                        uint32_t flag;
                        std::memcpy(&flag, src, sizeof(flag));
                        item = flag != 0;
                    }
                    else
                        std::memcpy(&item, src, sizeof(item));
                },
                value);
        info.parameters.push_back({desc.name, value});
    }
    for (const auto& slot : layout.textureSlots())
        info.textures.push_back(
            {slot.name, data ? data->textures().at(slot.slot) : asset::TextureAssetHandle{}});
    return info;
}

asset::MaterialTemplateAsset::CreateInfo
describeTemplate(const asset::MaterialTemplateAsset& schema)
{
    asset::MaterialTemplateAsset::CreateInfo info;
    info.program = schema.program();
    info.name = schema.name();
    info.materialSet = schema.parameterBlock().descriptor.set;
    for (const auto& p : schema.parameters())
        info.parameters.push_back({p.name, p.required});
    const auto resource = [&](asset::MaterialDescriptorBinding key)
    {
        for (const auto& b : schema.bindings())
            if (b.set == key.set && b.binding == key.binding && !b.names.empty())
                return b.names.front();
        throw std::runtime_error("Missing sampler or image metadata");
    };
    for (const auto& t : schema.textureSlots())
        info.textureSlots.push_back(
            {t.name, resource(t.imageBinding), resource(t.samplerBinding), t.required});
    return info;
}
} // namespace rubia::editor
