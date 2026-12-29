#pragma once
#include "asset/AssetManager.hpp"

namespace rubia::editor
{
// Reflect editable fields from the actual template, including custom shaders.
asset::MaterialAsset::CreateInfo materialFields(const asset::AssetManager& assets,
                                                asset::MaterialTemplateAssetHandle schema,
                                                asset::MaterialAssetHandle existing = {});
std::vector<asset::MaterialTextureSlotMetadata>
suggestSamplers(const asset::ShaderProgramAsset& program);
asset::MaterialTemplateAsset::CreateInfo
describeTemplate(const asset::MaterialTemplateAsset& schema);
} // namespace rubia::editor
