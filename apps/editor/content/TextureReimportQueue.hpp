#pragma once

#include "asset/AssetManager.hpp"
#include "render/ResourcePreparation.hpp"
#include "texture/TextureImportRegistry.hpp"
#include <deque>
#include <future>

namespace rubia::test
{
class AppSmokeTests;
}

namespace rubia::editor
{
// The host pumps this queue between frames and discards it before changing domains.
class TextureReimportQueue final
{
public:
    bool enqueue(importer::texture::TextureReimportRequest request);
    void process(asset::AssetManager&, importer::texture::TextureImportRegistry&,
                 render::ResourcePreparation* preparation, bool cpuOnly = false);
    void discard(importer::texture::TextureImportRegistry&, render::ResourcePreparation*) noexcept;
    bool busy() const { return activeTextureReimport_ || !pendingTextureReimports_.empty(); }
    auto active() const { return activeTextureReimport_; }
    static asset::TextureAsset cook(const importer::texture::TextureImportRecord&,
                                    const importer::texture::TextureImportSettings&,
                                    const asset::TextureAsset& previous,
                                    const std::filesystem::path& destination);

private:
    friend class rubia::test::AppSmokeTests;
    struct PreparedTextureReimport
    {
        importer::texture::TextureReimportRequest request;
        importer::texture::TextureImportRecord record;
        std::filesystem::path stagedPath;
        asset::TextureAsset replacementAsset;
        asset::AssetVersion<asset::TextureAsset> baseVersion;
        asset::AssetDomainId domain;
        std::string error;
    };

    std::deque<importer::texture::TextureReimportRequest> pendingTextureReimports_;
    struct TextureReimportTransaction;
    std::shared_ptr<TextureReimportTransaction> textureReimportTransaction_;
    std::future<PreparedTextureReimport> textureReimportFuture_;
    asset::TextureAssetHandle activeTextureReimport_;
    std::filesystem::path activeTextureReimportStagedPath_;
};
} // namespace rubia::editor
