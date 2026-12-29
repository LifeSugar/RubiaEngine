#pragma once
#include "asset/AssetManager.hpp"
#include "texture/TextureImportRegistry.hpp"

namespace rubia::editor
{
struct ImportOptions
{
    asset::ShaderStage stage = asset::ShaderStage::Vertex;
    std::string entryPoint = "main";
    asset::TextureColorSpace colorSpace = asset::TextureColorSpace::Srgb;
};

// A model's subordinate resources are addressed by their source-local table
// positions. Runtime handle generations never cross a scene file boundary.
struct EditorImports
{
    struct Source
    {
        std::filesystem::path path;
        ImportOptions options;
        asset::AnyAssetHandle root;
        std::vector<asset::TextureAssetHandle> textures;
        std::vector<asset::MaterialAssetHandle> materials;
    };
    std::filesystem::path cacheDirectory;
    std::vector<Source> sources;
    importer::texture::TextureImportRegistry textures;

    void registerTexture(const asset::AssetManager& assets, asset::TextureAssetHandle handle,
                         const std::filesystem::path& path,
                         std::optional<std::size_t> embeddedImage = {})
    {
        if (path.empty() || !assets.contains(handle))
            return;
        importer::texture::TextureImportRecord record;
        record.sourcePath = path;
        record.texture = handle;
        record.embeddedImage = embeddedImage;
        record.settings.colorSpace = assets.texture(handle).colorSpace();
        record.cookedPath = cacheDirectory / (std::to_string(handle.index) + ".ktx2");
        textures.registerTexture(std::move(record));
    }
};
} // namespace rubia::editor
