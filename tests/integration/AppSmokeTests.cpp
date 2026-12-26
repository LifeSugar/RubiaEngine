#include "AppSmokeTests.hpp"
#include "backend/VulkanApplicationBackend.hpp"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "resources/TextureUploadBuilder.hpp"
#include "resources/RetirementBatch.hpp"

#include "ApplicationGui.hpp"
#include "RuntimeGui.hpp"
#include "asset/AssetId.hpp"
#include "content/DemoContent.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"
#include "render/CullingSystem.hpp"
#include "render/MaterialKey.hpp"
#include "render/PipelineVariantKey.hpp"
#include "render/RenderFrameBuilder.hpp"
#include "render/RenderItemComparator.hpp"
#include "render/SceneRenderExtractor.hpp"
#include "texture/KtxTextureCooker.hpp"
#include "texture/KtxTextureImporter.hpp"
#include "vulkan/CommandPool.hpp"
#include "core/PreparedDrawList.hpp"
#include "vulkan/VulkanUploadService.hpp"
#include "vulkan/VulkanResourceDevice.hpp"

#include <imgui.h>
#include <ktx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace rubia
{
namespace test
{
namespace
{

[[nodiscard]] bool hasValidationIssue(
    const asset::ValidationReport& report,
    const std::string& code,
    asset::ValidationSeverity severity)
{
    return std::any_of(
        report.issues().begin(),
        report.issues().end(),
        [&](const asset::ValidationIssue& issue)
        {
            return issue.code == code && issue.severity == severity;
        });
}

void validateAssetId()
{
    constexpr std::string_view canonical =
        "00112233-4455-6677-8899-aabbccddeeff";
    const std::optional<asset::AssetId> parsed = asset::AssetId::parse(canonical);
    if (!parsed ||
        parsed->high != UINT64_C(0x0011223344556677) ||
        parsed->low != UINT64_C(0x8899aabbccddeeff) ||
        parsed->toString() != canonical)
    {
        throw std::runtime_error(
            "AssetId canonical serialization round trip failed");
    }

    const std::optional<asset::AssetId> uppercase = asset::AssetId::parse(
        "00112233-4455-6677-8899-AABBCCDDEEFF");
    if (!uppercase || *uppercase != *parsed ||
        asset::AssetId::parse("00112233445566778899aabbccddeeff") ||
        asset::AssetId::parse("00112233-4455-6677-8899-aabbccddeefg"))
    {
        throw std::runtime_error("AssetId parsing validation failed");
    }

    const std::optional<asset::AssetId> nil = asset::AssetId::parse(
        "00000000-0000-0000-0000-000000000000");
    if (!nil || nil->valid())
    {
        throw std::runtime_error("AssetId nil representation is invalid");
    }

    std::unordered_set<asset::AssetId> generatedIds;
    for (uint32_t index = 0; index < 64; ++index)
    {
        const asset::AssetId generated = asset::AssetId::generate();
        const std::optional<asset::AssetId> roundTrip =
            asset::AssetId::parse(generated.toString());
        if (!generated || !roundTrip || *roundTrip != generated ||
            (generated.high & UINT64_C(0x000000000000f000)) !=
                UINT64_C(0x0000000000004000) ||
            (generated.low & UINT64_C(0xc000000000000000)) !=
                UINT64_C(0x8000000000000000) ||
            !generatedIds.insert(generated).second)
        {
            throw std::runtime_error(
                "generated AssetId is invalid or duplicated");
        }
    }
}

void validateRenderKeys()
{
    constexpr render::MaterialKey olderMaterial =
        render::makeMaterialKey(asset::MaterialAssetHandle{4, 1});
    constexpr render::MaterialKey newerMaterial =
        render::makeMaterialKey(asset::MaterialAssetHandle{4, 2});
    if (!render::MaterialKeyLess{}(olderMaterial, newerMaterial) ||
        render::MaterialKeyLess{}(newerMaterial, olderMaterial))
    {
        throw std::runtime_error(
            "MaterialKey comparison is not deterministic");
    }

    asset::MaterialRenderState opaqueState = asset::makeOpaqueMaterialState();
    const render::PipelineVariantKey opaque = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        opaqueState);

    asset::MaterialRenderState alphaClipState = opaqueState;
    alphaClipState.alphaClipEnabled = true;
    const render::PipelineVariantKey alphaClip = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        alphaClipState);
    alphaClipState.alphaClipThreshold = 0.25f;
    const render::PipelineVariantKey alphaClipWithDifferentThreshold =
        render::makePipelineVariantKey(
            asset::MaterialTemplateAssetHandle{1, 1},
            alphaClipState);
    if (alphaClip != alphaClipWithDifferentThreshold)
    {
        throw std::runtime_error(
            "alpha-clip threshold incorrectly changes PipelineVariantKey");
    }

    asset::MaterialRenderState transparentState =
        asset::makeTransparentMaterialState();
    const render::PipelineVariantKey transparent = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        transparentState);

    if (opaque == alphaClip || opaque == transparent ||
        !render::PipelineVariantKeyLess{}(opaque, alphaClip) ||
        render::PipelineVariantKeyLess{}(alphaClip, opaque) ||
        !render::PipelineVariantKeyLess{}(alphaClip, transparent) ||
        render::PipelineVariantKeyLess{}(transparent, alphaClip))
    {
        throw std::runtime_error(
            "PipelineVariantKey comparison produced an invalid order");
    }

    asset::MaterialRenderState depthDisabledA = opaqueState;
    depthDisabledA.depth.testEnabled = false;
    depthDisabledA.depth.writeEnabled = false;
    depthDisabledA.depth.compare = asset::DepthCompare::Never;
    asset::MaterialRenderState depthDisabledB = depthDisabledA;
    depthDisabledB.depth.compare = asset::DepthCompare::Greater;
    if (render::makePipelineVariantKey(
            asset::MaterialTemplateAssetHandle{1, 1},
            depthDisabledA) !=
        render::makePipelineVariantKey(
            asset::MaterialTemplateAssetHandle{1, 1},
            depthDisabledB))
    {
        throw std::runtime_error(
            "ignored depth compare operation was not canonicalized");
    }
}

void validateRenderItemComparators()
{
    if (render::detail::opaqueDepthSortBucket(0.125f) !=
            render::detail::opaqueDepthSortBucket(0.499f) ||
        render::detail::opaqueDepthSortBucket(0.5f) !=
            render::detail::opaqueDepthSortBucket(1.999f) ||
        render::detail::opaqueDepthSortBucket(2.0f) !=
            render::detail::opaqueDepthSortBucket(7.999f) ||
        render::detail::opaqueDepthSortBucket(8.0f) !=
            render::detail::opaqueDepthSortBucket(31.999f) ||
        render::detail::opaqueDepthSortBucket(0.499f) >=
            render::detail::opaqueDepthSortBucket(0.5f) ||
        render::detail::opaqueDepthSortBucket(1.999f) >=
            render::detail::opaqueDepthSortBucket(2.0f) ||
        render::detail::opaqueDepthSortBucket(7.999f) >=
            render::detail::opaqueDepthSortBucket(8.0f))
    {
        throw std::runtime_error(
            "opaque depth bucket quantization produced invalid boundaries");
    }

    render::RenderItem regularNear{};
    regularNear.material = asset::MaterialAssetHandle{1, 1};
    regularNear.materialKey = render::makeMaterialKey(regularNear.material);
    regularNear.mesh = asset::MeshAssetHandle{1, 1};
    regularNear.pipelineKey = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        asset::makeOpaqueMaterialState());
    regularNear.queue = render::RenderQueue::Opaque;
    regularNear.viewDepth = 2.0f;
    regularNear.candidateIndex = 2;

    render::RenderItem regularFar = regularNear;
    regularFar.viewDepth = 10.0f;
    regularFar.candidateIndex = 3;

    render::RenderItem lowerMaterial = regularNear;
    lowerMaterial.material = asset::MaterialAssetHandle{0, 1};
    lowerMaterial.materialKey = render::makeMaterialKey(
        lowerMaterial.material);
    lowerMaterial.viewDepth = 20.0f;
    lowerMaterial.candidateIndex = 1;

    asset::MaterialRenderState doubleSidedState = asset::makeOpaqueMaterialState();
    doubleSidedState.doubleSided = true;
    render::RenderItem alternatePipeline = regularNear;
    alternatePipeline.pipelineKey = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        doubleSidedState);
    alternatePipeline.material = asset::MaterialAssetHandle{9, 1};
    alternatePipeline.materialKey = render::makeMaterialKey(
        alternatePipeline.material);
    alternatePipeline.viewDepth = 15.0f;
    alternatePipeline.candidateIndex = 5;

    render::RenderItem alphaClip = regularNear;
    alphaClip.queue = render::RenderQueue::AlphaClip;
    asset::MaterialRenderState alphaClipState = asset::makeOpaqueMaterialState();
    alphaClipState.alphaClipEnabled = true;
    alphaClip.pipelineKey = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        alphaClipState);
    alphaClip.viewDepth = 1.0f;
    alphaClip.candidateIndex = 4;

    std::vector<render::RenderItem> opaque = {
        alphaClip,
        regularFar,
        regularNear,
        alternatePipeline,
        lowerMaterial
    };
    std::sort(
        opaque.begin(),
        opaque.end(),
        render::OpaqueRenderItemComparator{});
    if (opaque[0].candidateIndex != 2 ||
        opaque[1].candidateIndex != 5 ||
        opaque[2].candidateIndex != 1 ||
        opaque[3].candidateIndex != 3 ||
        opaque[4].candidateIndex != 4)
    {
        throw std::runtime_error(
            "opaque RenderItem comparator produced an invalid order");
    }

    render::RenderItem transparentNear = regularNear;
    transparentNear.queue = render::RenderQueue::Transparent;
    transparentNear.pipelineKey = render::makePipelineVariantKey(
        asset::MaterialTemplateAssetHandle{1, 1},
        asset::makeTransparentMaterialState());
    transparentNear.candidateIndex = 7;

    render::RenderItem transparentFarHighMaterial = transparentNear;
    transparentFarHighMaterial.viewDepth = 10.0f;
    transparentFarHighMaterial.candidateIndex = 6;

    render::RenderItem transparentFarLowMaterial =
        transparentFarHighMaterial;
    transparentFarLowMaterial.material = asset::MaterialAssetHandle{0, 1};
    transparentFarLowMaterial.materialKey = render::makeMaterialKey(
        transparentFarLowMaterial.material);
    transparentFarLowMaterial.candidateIndex = 5;

    std::vector<render::RenderItem> transparent = {
        transparentNear,
        transparentFarHighMaterial,
        transparentFarLowMaterial
    };
    std::sort(
        transparent.begin(),
        transparent.end(),
        render::TransparentRenderItemComparator{});
    if (transparent[0].candidateIndex != 5 ||
        transparent[1].candidateIndex != 6 ||
        transparent[2].candidateIndex != 7)
    {
        throw std::runtime_error(
            "transparent RenderItem comparator produced an invalid order");
    }
}

void validateCullingSystem()
{
    render::Camera testCamera;
    render::Camera::Config cameraConfig{};
    cameraConfig.fov = 90.0f;
    cameraConfig.aspectRatio = 1.0f;
    cameraConfig.nearPlane = 0.1f;
    cameraConfig.farPlane = 10.0f;
    testCamera.setConfig(cameraConfig);

    render::RenderView view = testCamera.makeRenderView();
    view.cullingMask = render::RenderLayer::World;
    view.cullingFlags = render::CullingFlags::All;

    std::vector<render::RenderCandidate> candidates(4);
    candidates[0].worldBounds = {
        {-0.1f, -0.1f, -1.1f},
        { 0.1f,  0.1f, -0.9f}
    };
    candidates[1].worldBounds = {
        {-0.1f, -0.1f, 0.9f},
        { 0.1f,  0.1f, 1.1f}
    };
    candidates[2].worldBounds = candidates[1].worldBounds;
    candidates[2].boundsCullingMode = render::BoundsCullingMode::Disabled;
    candidates[3].worldBounds = candidates[0].worldBounds;
    candidates[3].layerMask = render::RenderLayer::Editor;

    const render::CullingResults culled =
        render::CullingSystem{}.cull(candidates, view);
    if (culled.inputCount != 4 || culled.visibleCount() != 2 ||
        culled.visibleCandidateIndices[0] != 0 ||
        culled.visibleCandidateIndices[1] != 2 ||
        culled.layerCulledCount != 1 ||
        culled.frustumCulledCount != 1 ||
        culled.boundsCullingDisabledCount != 1)
    {
        throw std::runtime_error(
            "culling system produced unexpected visibility results");
    }

    view.cullingFlags = render::CullingFlags::None;
    const render::CullingResults unculled =
        render::CullingSystem{}.cull(candidates, view);
    if (unculled.visibleCount() != candidates.size() ||
        unculled.layerCulledCount != 0 ||
        unculled.frustumCulledCount != 0)
    {
        throw std::runtime_error(
            "disabled culling did not preserve every candidate");
    }

    render::Camera otherCamera;
    if (otherCamera.viewId() == testCamera.viewId())
    {
        throw std::runtime_error("different cameras reused a RenderViewId");
    }
    const uint64_t previousRevision = testCamera.gpuDataRevision();
    testCamera.setPosition(math::Vec3(1.0f, 0.0f, 0.0f));
    const render::RenderView changedView = testCamera.makeRenderView();
    if (changedView.id != view.id ||
        changedView.gpuDataRevision == previousRevision)
    {
        throw std::runtime_error(
            "camera RenderView identity or GPU revision is invalid");
    }
}

void validateOfflineMaterialAssets(
    asset::AssetManager& assets,
    const editor::DemoContent& content,
    const importer::texture::TextureImportRegistry& textureImports)
{
    const asset::TextureAsset& flatNormal = assets.texture(
        content.defaultNormalTexture);
    if (flatNormal.colorSpace() != asset::TextureColorSpace::Linear ||
        flatNormal.payload().size() != 4 ||
        flatNormal.payload()[0] != std::byte{0x80} ||
        flatNormal.payload()[1] != std::byte{0x80} ||
        flatNormal.payload()[2] != std::byte{0xff})
    {
        throw std::runtime_error(
            "default normal texture is not a linear flat tangent-space normal");
    }

    bool foundImportedPbrMaterial = false;
    const asset::ModelAsset& model = assets.model(content.model);
    for (const asset::ModelNode& node : model.nodes())
    {
        for (asset::MeshAssetHandle meshHandle : node.meshes)
        {
            for (const asset::SubmeshData& submesh :
                 assets.mesh(meshHandle).submeshes())
            {
                const asset::MaterialAsset& material =
                    assets.material(submesh.material);
                if (material.textures().size() != 5)
                {
                    continue;
                }
                foundImportedPbrMaterial = true;
                const auto colorSpace = [&](uint32_t slot)
                {
                    return assets.texture(
                        material.textures()[slot]).colorSpace();
                };
                if (colorSpace(0) != asset::TextureColorSpace::Srgb ||
                    colorSpace(1) != asset::TextureColorSpace::Linear ||
                    colorSpace(2) != asset::TextureColorSpace::Linear ||
                    colorSpace(3) != asset::TextureColorSpace::Linear ||
                    colorSpace(4) != asset::TextureColorSpace::Srgb)
                {
                    throw std::runtime_error(
                        "glTF material textures use incorrect semantic color spaces");
                }

                const auto validateImportSettings =
                    [&](uint32_t slot,
                        asset::TextureColorSpace expectedColorSpace,
                        asset::TextureFormat expectedFormat,
                        bool expectedNormalMap)
                    {
                        const asset::TextureAssetHandle texture =
                            material.textures()[slot];
                        const importer::texture::TextureImportRecord* record =
                            textureImports.find(texture);
                        if (record == nullptr)
                        {
                            if (texture != content.defaultTexture &&
                                texture != content.defaultDataTexture &&
                                texture != content.defaultNormalTexture)
                            {
                                throw std::runtime_error(
                                    "imported material texture has no reimport provenance");
                            }
                            return;
                        }
                        if (
                            record->settings.colorSpace != expectedColorSpace ||
                            !record->settings.generateMipmaps ||
                            record->settings.basis.encoding !=
                                importer::texture::KtxPayloadEncoding::Uastc ||
                            record->settings.basis.normalMap !=
                                expectedNormalMap ||
                            record->settings.transcodeFormat != expectedFormat ||
                            !record->settings.highQualityTranscode)
                        {
                            throw std::runtime_error(
                                "DemoContent texture import policy produced incorrect settings");
                        }
                    };
                validateImportSettings(
                    0,
                    asset::TextureColorSpace::Srgb,
                    asset::TextureFormat::BC7UNorm,
                    false);
                validateImportSettings(
                    1,
                    asset::TextureColorSpace::Linear,
                    asset::TextureFormat::BC7UNorm,
                    false);
                validateImportSettings(
                    2,
                    asset::TextureColorSpace::Linear,
                    asset::TextureFormat::BC5UNorm,
                    true);
                validateImportSettings(
                    3,
                    asset::TextureColorSpace::Linear,
                    asset::TextureFormat::BC7UNorm,
                    false);
                validateImportSettings(
                    4,
                    asset::TextureColorSpace::Srgb,
                    asset::TextureFormat::BC7UNorm,
                    false);
            }
        }
    }
    if (!foundImportedPbrMaterial)
    {
        throw std::runtime_error(
            "demo model contains no imported PBR material to validate");
    }

    const asset::ShaderAsset& fragmentShader = assets.shader(
        content.pbrFragmentShader);
    const auto materialBlock = std::find_if(
        fragmentShader.interface().parameterBlocks.begin(),
        fragmentShader.interface().parameterBlocks.end(),
        [](const asset::ShaderParameterBlockDesc& block)
        {
            return block.set == 1 && block.binding == 0;
        });
    // Slang includes the trailing 16-byte struct alignment in the block size.
    if (fragmentShader.interface().signature == 0 ||
        materialBlock == fragmentShader.interface().parameterBlocks.end() ||
        materialBlock->byteSize != 48 ||
        materialBlock->members.size() != 4)
    {
        throw std::runtime_error(
            "Slang reflection produced an invalid material interface (expected 48-byte aligned block)");
    }

    const asset::MaterialTemplateAsset& materialTemplate =
        assets.materialTemplate(content.materialTemplate);
    asset::MaterialTemplateAsset::CreateInfo templateInfo{};
    templateInfo.name = materialTemplate.name();
    templateInfo.program = materialTemplate.program();
    templateInfo.textureSlots = {
        {"baseColorTexture", "baseColorTexture", "baseColorSampler"},
        {"metallicRoughnessTexture", "metallicRoughnessTexture", "metallicRoughnessSampler"},
        {"normalTexture", "normalTexture", "normalSampler"},
        {"occlusionTexture", "occlusionTexture", "occlusionSampler"},
        {"emissiveTexture", "emissiveTexture", "emissiveSampler"}
    };
    for (const auto& member : materialBlock->members)
    {
        const auto parameter = std::find_if(materialTemplate.parameters().begin(), materialTemplate.parameters().end(),
            [&](const auto& value) { return value.name == member.name; });
        if (parameter == materialTemplate.parameters().end() || parameter->byteOffset != member.offset ||
            asset::MaterialTemplateAsset::valueSize(parameter->type) != member.size)
            throw std::runtime_error("generated material layout does not match Slang reflection");
    }

    const asset::ValidationReport currentTemplateReport =
        assets.validateMaterialTemplate(templateInfo);
    if (!currentTemplateReport.valid() ||
        hasValidationIssue(
            currentTemplateReport,
            "Template.InactiveImageBinding",
            asset::ValidationSeverity::Warning) ||
        !assets.isMaterialTemplateCurrent(content.materialTemplate))
    {
        throw std::runtime_error(
            "valid material template did not pass offline validation");
    }

    asset::MaterialTemplateAsset::CreateInfo invalidTemplate = templateInfo;
    invalidTemplate.parameters.push_back({"missingParameter", true});
    const asset::ValidationReport invalidTemplateReport =
        assets.validateMaterialTemplate(invalidTemplate);
    if (invalidTemplateReport.valid() ||
        !hasValidationIssue(
            invalidTemplateReport,
            "Template.InvalidParameterMetadata",
            asset::ValidationSeverity::Error))
    {
        throw std::runtime_error(
            "invalid material template passed shader-interface validation");
    }

    asset::MaterialAsset::CreateInfo invalidMaterial{};
    invalidMaterial.name = "Invalid Offline Material";
    invalidMaterial.materialTemplate = content.materialTemplate;
    invalidMaterial.parameters = {
        {"baseColorFactor", math::Vec4(1.0f)},
        {"emissiveFactor", math::Vec3(0.0f)},
        {"metallicFactor", 0.0f},
        {"roughnessFactor", math::Vec4(1.0f)}
    };
    invalidMaterial.textures = {
        {"baseColorTexture", content.defaultTexture},
        {"metallicRoughnessTexture", content.defaultDataTexture},
        {"normalTexture", content.defaultNormalTexture},
        {"occlusionTexture", content.defaultDataTexture},
        {"emissiveTexture", content.defaultTexture}
    };
    const asset::ValidationReport invalidMaterialReport =
        assets.validateMaterial(invalidMaterial);
    if (invalidMaterialReport.valid() ||
        !hasValidationIssue(
            invalidMaterialReport,
            "Material.ParameterTypeMismatch",
            asset::ValidationSeverity::Error))
    {
        throw std::runtime_error(
            "invalid material instance passed template validation");
    }

    bool creationRejected = false;
    try
    {
        static_cast<void>(assets.createMaterial(
            std::move(invalidMaterial)));
    }
    catch (const asset::AssetValidationError& error)
    {
        creationRejected = hasValidationIssue(
            error.report(),
            "Material.ParameterTypeMismatch",
            asset::ValidationSeverity::Error);
    }
    if (!creationRejected)
    {
        throw std::runtime_error(
            "AssetManager accepted an invalid material instance");
    }
}


void validateRenderFrame(const render::RenderFrame& renderFrame)
{
    if (renderFrame.renderList.empty())
    {
        throw std::runtime_error(
            "scene extraction produced no render objects");
    }

    const auto validateItems = [&](const auto& items)
    {
        for (const render::RenderItem& item : items)
        {
            if (item.objectIndex >=
                    renderFrame.renderList.objectData.size() ||
                !std::isfinite(item.viewDepth) ||
                !item.mesh ||
                !item.material ||
                !item.materialKey ||
                !item.pipelineKey)
            {
                throw std::runtime_error(
                    "render-list construction produced an invalid item");
            }
        }
    };
    validateItems(renderFrame.renderList.opaque);
    validateItems(renderFrame.renderList.transparent);
}

void validateVulkanDrawListCompilation(
    const render::RenderFrame& renderFrame,
    const render::RenderAssetStore& renderAssets,
    rhi::vulkan::VulkanRenderer& renderer)
{
    const render::PreparedDrawList resolved = renderer.compileDrawList(
        renderFrame.renderList,
        renderAssets);
    if (resolved.size() != renderFrame.renderList.size())
    {
        throw std::runtime_error(
            "Vulkan draw-list compilation changed the draw count");
    }

    render::RenderList staleList = renderFrame.renderList;
    render::RenderItem* staleItem = !staleList.opaque.empty()
        ? &staleList.opaque.front()
        : &staleList.transparent.front();
    ++staleItem->mesh.generation;

    bool staleHandleRejected = false;
    try
    {
        static_cast<void>(renderer.compileDrawList(
            staleList,
            renderAssets));
    }
    catch (const std::invalid_argument&)
    {
        staleHandleRejected = true;
    }
    if (!staleHandleRejected)
    {
        throw std::runtime_error(
            "Vulkan draw-list compilation accepted a stale GPU handle");
    }
}

void validateTextureFormats()
{
    const asset::TextureFormatInfo rgba8 =
        asset::textureFormatInfo(asset::TextureFormat::RGBA8UNorm);
    const asset::TextureFormatInfo bc1 =
        asset::textureFormatInfo(asset::TextureFormat::BC1RGBAUNorm);
    const asset::TextureFormatInfo bc7 =
        asset::textureFormatInfo(asset::TextureFormat::BC7UNorm);
    if (rgba8.compressed || rgba8.bytesPerBlock != 4 ||
        !rgba8.supportsSrgb ||
        !bc1.compressed || bc1.blockWidth != 4 ||
        bc1.blockHeight != 4 || bc1.bytesPerBlock != 8 ||
        !bc1.supportsSrgb ||
        !bc7.compressed || bc7.bytesPerBlock != 16 ||
        !bc7.supportsSrgb ||
        textureMipByteSize(asset::TextureFormat::RGBA8UNorm, 4, 4) != 64 ||
        textureMipByteSize(asset::TextureFormat::BC1RGBAUNorm, 7, 5) != 32 ||
        textureMipByteSize(asset::TextureFormat::BC7UNorm, 2, 2) != 16)
    {
        throw std::runtime_error("texture format layout validation failed");
    }
}

class TemporaryDirectory final
{
public:
    explicit TemporaryDirectory(std::filesystem::path path)
        : path_(std::move(path))
    {
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept
    {
        return path_;
    }

private:
    std::filesystem::path path_;
};

void validateKtxFileCookAndImport()
{
    const auto suffix = std::chrono::high_resolution_clock::now()
        .time_since_epoch().count();
    const TemporaryDirectory temporary(
        std::filesystem::temp_directory_path() /
        ("learnvulkan_toktx_" + std::to_string(suffix)));
    const std::filesystem::path inputPath =
        temporary.path() / "source.ppm";
    const std::filesystem::path outputPath =
        temporary.path() / "cooked.ktx2";

    {
        std::ofstream input(inputPath, std::ios::binary);
        constexpr std::array<uint8_t, 48> pixels{
            255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255,
            0, 255, 0, 0, 0, 255, 255, 255, 255, 255, 0, 0,
            0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0,
            255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255};
        input << "P6\n4 4\n255\n";
        input.write(
            reinterpret_cast<const char*>(pixels.data()),
            static_cast<std::streamsize>(pixels.size()));
        if (!input)
        {
            throw std::runtime_error(
                "failed to write the toktx smoke-test source image");
        }
    }

    importer::texture::KtxTextureCooker::Request request{};
    request.inputPath = inputPath;
    request.outputPath = outputPath;
    request.colorSpace = asset::TextureColorSpace::Srgb;
    request.generateMipmaps = true;
    request.mipFilter = importer::texture::TextureMipFilter::Mitchell;
    request.mipEdgeMode = importer::texture::TextureMipEdgeMode::Clamp;
    request.basis.encoding = importer::texture::KtxPayloadEncoding::Uastc;
    request.basis.uastcQualityLevel = 0;
    request.basis.threadCount = 1;
    request.zstdLevel = 1;

    importer::texture::KtxTextureImporter::CreateInfo importInfo{};
    importInfo.name = "toktx file pipeline smoke texture";
    importInfo.transcodeFormat = asset::TextureFormat::BC7UNorm;
    const asset::TextureAsset::CreateInfo textureInfo =
        importer::texture::KtxTextureCooker{}.cookAndImport(request, importInfo);
    if (!std::filesystem::is_regular_file(outputPath) ||
        textureInfo.format != asset::TextureFormat::BC7UNorm ||
        textureInfo.colorSpace != asset::TextureColorSpace::Srgb ||
        textureInfo.mipLevels.size() != 3 ||
        textureInfo.payload.size() != 48)
    {
        throw std::runtime_error(
            "toktx local-file cook/import pipeline produced invalid texture data");
    }
}

[[noreturn]] void throwKtxTestError(
    const char* operation,
    KTX_error_code error)
{
    throw std::runtime_error(
        std::string(operation) + ": " + ktxErrorString(error));
}

std::vector<uint8_t> makeKtx2Fixture(bool basisEncoded)
{
    ktxTextureCreateInfo createInfo{};
    createInfo.vkFormat = basisEncoded
        ? VK_FORMAT_R8G8B8A8_UNORM
        : VK_FORMAT_BC7_UNORM_BLOCK;
    createInfo.baseWidth = 4;
    createInfo.baseHeight = 4;
    createInfo.baseDepth = 1;
    createInfo.numDimensions = 2;
    createInfo.numLevels = 3;
    createInfo.numLayers = 1;
    createInfo.numFaces = 1;

    ktxTexture2* rawTexture = nullptr;
    KTX_error_code error = ktxTexture2_Create(
        &createInfo,
        KTX_TEXTURE_CREATE_ALLOC_STORAGE,
        &rawTexture);
    if (error != KTX_SUCCESS)
    {
        throwKtxTestError("failed to create KTX2 test texture", error);
    }
    using TexturePointer =
        std::unique_ptr<ktxTexture2, decltype(&ktxTexture2_Destroy)>;
    TexturePointer texture(rawTexture, &ktxTexture2_Destroy);

    for (uint32_t mipLevel = 0; mipLevel < createInfo.numLevels; ++mipLevel)
    {
        const uint32_t width = std::max(1u, createInfo.baseWidth >> mipLevel);
        const uint32_t height = std::max(1u, createInfo.baseHeight >> mipLevel);
        const asset::TextureFormat format = basisEncoded
            ? asset::TextureFormat::RGBA8UNorm
            : asset::TextureFormat::BC7UNorm;
        std::vector<uint8_t> levelData(
            textureMipByteSize(format, width, height),
            static_cast<uint8_t>(0x40 + mipLevel * 0x20));
        error = ktxTexture_SetImageFromMemory(
            ktxTexture(texture.get()),
            mipLevel,
            0,
            0,
            levelData.data(),
            levelData.size());
        if (error != KTX_SUCCESS)
        {
            throwKtxTestError("failed to populate KTX2 test mip", error);
        }
    }

    if (basisEncoded)
    {
        error = ktxTexture2_CompressBasis(texture.get(), 128);
        if (error != KTX_SUCCESS)
        {
            throwKtxTestError("failed to Basis-encode KTX2 test texture", error);
        }
    }

    ktx_uint8_t* encodedData = nullptr;
    ktx_size_t encodedSize = 0;
    error = ktxTexture2_WriteToMemory(
        texture.get(),
        &encodedData,
        &encodedSize);
    if (error != KTX_SUCCESS)
    {
        throwKtxTestError("failed to serialize KTX2 test texture", error);
    }
    using EncodedPointer =
        std::unique_ptr<ktx_uint8_t, decltype(&std::free)>;
    EncodedPointer encoded(encodedData, &std::free);
    return std::vector<uint8_t>(encoded.get(), encoded.get() + encodedSize);
}

void validateKtxTextureImportAndUpload(const rhi::vulkan::Device& device)
{
    const importer::texture::KtxTextureImporter importer;
    importer::texture::KtxTextureImporter::CreateInfo importInfo{};
    importInfo.name = "Direct BC7 KTX2 smoke texture";

    const std::vector<uint8_t> directBytes = makeKtx2Fixture(false);
    asset::TextureAsset::CreateInfo directInfo = importer.importMemory(
        directBytes.data(),
        directBytes.size(),
        importInfo);
    if (directInfo.format != asset::TextureFormat::BC7UNorm ||
        directInfo.colorSpace != asset::TextureColorSpace::Linear ||
        directInfo.payload.size() != 48 ||
        directInfo.mipLevels.size() != 3)
    {
        throw std::runtime_error(
            "direct BC7 KTX2 import produced invalid asset metadata");
    }

    importInfo.name = "Basis-to-BC7 KTX2 smoke texture";
    importInfo.transcodeFormat = asset::TextureFormat::BC7UNorm;
    const std::vector<uint8_t> basisBytes = makeKtx2Fixture(true);
    asset::TextureAsset::CreateInfo textureInfo = importer.importMemory(
        basisBytes.data(),
        basisBytes.size(),
        importInfo);
    if (textureInfo.format != asset::TextureFormat::BC7UNorm ||
        textureInfo.colorSpace != asset::TextureColorSpace::Linear ||
        textureInfo.payload.size() != 48 ||
        textureInfo.mipLevels.size() != 3)
    {
        throw std::runtime_error(
            "Basis-to-BC7 KTX2 transcode produced invalid asset metadata");
    }

    rhi::vulkan::VulkanResourceDevice resourceDevice(device);
    rhi::vulkan::VulkanUploadService uploads(device);
    rhi::vulkan::VulkanUploadAdapter uploadAdapter(uploads);
    auto texture = std::make_shared<const asset::TextureAsset>(std::move(textureInfo));
    auto gpuTextureInfo = render::makeTextureCreateInfo(*texture);
    gpuTextureInfo.viewRange.baseMipLevel = 1;
    gpuTextureInfo.viewRange.mipLevels = 2;
    auto target = std::make_shared<render::TextureResource>();
    target->allocate(resourceDevice, gpuTextureInfo);
    auto request = render::makeTextureUploadRequest(target, texture);
    const auto result = uploadAdapter.tryEnqueue(request);
    if (!result.accepted())
    {
        throw std::runtime_error("BC7 upload request rejected: " + result.error);
    }
    uploadAdapter.drain();
    if (uploadAdapter.query(result.ticket).state != rhi::UploadState::Completed)
    {
        throw std::runtime_error("BC7 upload failed");
    }
    uploadAdapter.releaseTicket(result.ticket);
    const auto& gpuTexture = *target;
    if (!gpuTexture || gpuTexture.format() != rhi::Format::BC7UNorm)
    {
        throw std::runtime_error(
            "transcoded BC7 KTX2 upload produced an invalid GPU texture");
    }
}

asset::TextureAsset::CreateInfo cloneTextureCreateInfo(
    const asset::TextureAsset& source,
    std::string name)
{
    asset::TextureAsset::CreateInfo result{};
    result.name = std::move(name);
    result.width = source.width();
    result.height = source.height();
    result.format = source.format();
    result.colorSpace = source.colorSpace();
    result.sampler = source.sampler();
    result.payload = source.payload();
    result.mipLevels = source.mipLevels();
    return result;
}

void validateStableTextureAssetReplacement()
{
    asset::AssetManager assets;
    asset::TextureAsset::CreateInfo original{};
    original.name = "Original";
    original.width = 1;
    original.height = 1;
    original.format = asset::TextureFormat::RGBA8UNorm;
    original.payload = {
        std::byte{0x10},
        std::byte{0x20},
        std::byte{0x30},
        std::byte{0xff}};
    const asset::TextureAssetHandle handle =
        assets.createTexture(std::move(original));

    asset::TextureAsset::CreateInfo replacement = cloneTextureCreateInfo(
        assets.texture(handle),
        "Replacement");
    replacement.payload[0] = std::byte{0x80};
    asset::TextureAsset previous = assets.replaceTexture(
        handle,
        asset::TextureAsset(std::move(replacement)));
    if (!assets.contains(handle) ||
        assets.texture(handle).name() != "Replacement" ||
        previous.name() != "Original" ||
        assets.texture(handle).payload()[0] != std::byte{0x80})
    {
        throw std::runtime_error(
            "TextureAsset replacement did not preserve its handle and content boundary");
    }
}

void validateGpuTextureReplacement(rhi::vulkan::VulkanRenderer& renderer,
                                   asset::AssetManager& assets,
                                   render::RenderAssetStore& renderAssets,
                                   asset::TextureAssetHandle handle)
{
    const auto originalView = renderAssets.texture(handle).view();
    static_cast<void>(assets.replaceTexture(handle,
        asset::TextureAsset(cloneTextureCreateInfo(assets.texture(handle), "GPU replacement texture"))));
    const auto result = renderer.prepareTexture(renderAssets, assets.snapshot(handle));
    if (!result.accepted() || renderAssets.texture(handle).view() != originalView)
        throw std::runtime_error("texture replacement failed admission or published early");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!render::resourcePreparationFinished(renderer.resourcePreparationStatus(result.ticket).state) &&
           std::chrono::steady_clock::now() < deadline)
    {
        renderer.advanceResourcePreparation();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (renderer.resourcePreparationStatus(result.ticket).state != render::ResourcePreparationState::Ready ||
        renderAssets.texture(handle).view() == originalView)
        throw std::runtime_error("asynchronous texture replacement failed");
    renderer.releaseResourcePreparation(result.ticket);
}

} // namespace

editor::VulkanApplicationBackend& AppSmokeTests::vulkanBackend(editor::App& app)
{
    auto* backend = dynamic_cast<editor::VulkanApplicationBackend*>(app.backend_.get());
    if (!backend) throw std::logic_error("test requires the Vulkan backend");
    return *backend;
}

void AppSmokeTests::runAssetImportTest()
{
    editor::App app;

    validateAssetId();
    validateTextureFormats();
    validateStableTextureAssetReplacement();
    validateKtxFileCookAndImport();
    validateRenderKeys();
    validateRenderItemComparators();
    validateCullingSystem();
    const editor::App::RunConfig config{};
    app.demoContent = editor::DemoContentLoader::load(
        app.assetManager,
        app.scene,
        config.demoContent,
        &app.textureImports);
    if (app.textureImports.size() == 0)
    {
        throw std::runtime_error(
            "extracted glTF registered no texture reimport provenance");
    }
    validateOfflineMaterialAssets(
        app.assetManager,
        app.demoContent,
        app.textureImports);

    const std::vector<render::RenderCandidate> candidates =
        render::SceneRenderExtractor{}.extract(app.scene, app.assetManager);
    if (candidates.empty())
    {
        throw std::runtime_error(
            "CPU-only scene extraction produced no render candidates");
    }
    for (const render::RenderCandidate& candidate : candidates)
    {
        if (!app.assetManager.contains(candidate.mesh) ||
            !app.assetManager.contains(candidate.material) ||
            !candidate.worldBounds.valid())
        {
            throw std::runtime_error(
                "CPU-only scene extraction produced an invalid candidate");
        }
    }

    render::Camera frontendCamera;
    frontendCamera.setPosition(math::Vec3(0.0f, 1.0f, 0.5f));
    frontendCamera.setRotation(math::Vec3(-60.0f, 0.0f, 0.0f));
    frontendCamera.setAspect(16.0f / 9.0f);
    frontendCamera.Update();
    const render::RenderFrame frontendFrame = render::buildRenderFrame(
        app.scene,
        app.assetManager,
        frontendCamera.makeRenderView());
    validateRenderFrame(frontendFrame);

    const asset::ModelAsset& model =
        app.assetManager.model(app.demoContent.model);
    for (const asset::ModelNode& node : model.nodes())
    {
        for (asset::MeshAssetHandle meshHandle : node.meshes)
        {
            if (!app.assetManager.mesh(meshHandle).localBounds().valid())
            {
                throw std::runtime_error(
                    "imported mesh produced invalid local bounds");
            }
        }
    }
}

void AppSmokeTests::runRenderTest()
{
    editor::App app;
    editor::RuntimeGui gui;
    editor::App::RunConfig config;
    config.resourcePreparation.material.parameterMemory = render::MaterialParameterMemory::HostVisible;
    runRenderTest(app, config, gui);
}

void AppSmokeTests::runRenderTest(
    editor::App& app,
    const editor::App::RunConfig& config,
    editor::ApplicationGui& gui)
{
    app.initWindow(config, false);
    app.initBackend(config);
    app.setupCamera();
    if ((!app.backend_ || !app.backend_->ready()) || app.backend_->sceneReady() ||
        !app.assetManager.modelHandles().empty())
    {
        throw std::runtime_error("presentation startup unexpectedly depends on scene assets");
    }
    validateKtxTextureImportAndUpload(vulkanBackend(app).context().device());
    app.initImGui(config);
    app.guiRenderBridge.attach(app.backend_->guiHost(), app.renderAssets, app.imguiLayer.rendererBackend());
    editor::ApplicationGuiContext guiContext{
        app.assetManager,
        app.scene,
        app.guiRenderBridge
    };
    gui.attach(guiContext);
    const auto drawLoadingFrame = [&]
    {
        app.window.pollEvents();
        app.imguiLayer.beginFrame();
        app.drawGui(gui);
        const render::GuiOverlay* drawData = app.imguiLayer.endFrame();
        const auto result = app.backend_->renderGui(drawData);
        if (render::needsResize(result))
        {
            app.reconfigurePresentation(gui);
        }
    };
    drawLoadingFrame();
    app.reconfigurePresentation(gui);
    drawLoadingFrame();

    // A missing resource must leave presentation, resize and retry usable.
    app.contentLoadConfig_ = config.demoContent;
    app.contentLoadConfig_.pbrVertexShader = "__missing_startup_shader__.spv";
    app.startContentLoading();
    auto loadingDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (app.contentLoadStatus_.state == editor::ContentLoadState::Preparing &&
        std::chrono::steady_clock::now() < loadingDeadline)
    {
        app.resourcePreparation().advance();
        app.updateContentLoading();
        drawLoadingFrame();
    }
    if (app.contentLoadStatus_.state != editor::ContentLoadState::Failed ||
        (!app.backend_ || !app.backend_->ready()) || app.backend_->sceneReady() ||
        !app.assetManager.textureHandles().empty())
    {
        throw std::runtime_error("failed content import did not preserve the empty GUI session");
    }
    app.reconfigurePresentation(gui);
    drawLoadingFrame();

    app.contentLoadConfig_ = config.demoContent;
    app.startContentLoading();
    std::size_t uploadFrames = 0;
    loadingDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    while (app.contentLoadStatus_.state != editor::ContentLoadState::Ready &&
        std::chrono::steady_clock::now() < loadingDeadline)
    {
        app.resourcePreparation().advance();
        app.updateContentLoading();
        if (app.contentLoadStatus_.state == editor::ContentLoadState::Failed)
        {
            throw std::runtime_error(app.contentLoadStatus_.message);
        }
        if (app.contentLoadStatus_.state == editor::ContentLoadState::Ready)
        {
            break;
        }
        if (!app.assetManager.textureHandles().empty() || !app.scene.nodes().empty())
        {
            throw std::runtime_error("partially loaded content leaked into the live GUI");
        }
        if (app.contentLoadStatus_.state == editor::ContentLoadState::Uploading)
        {
            ++uploadFrames;
        }
        drawLoadingFrame();
    }
    if (!app.backend_->sceneReady() || uploadFrames == 0)
    {
        throw std::runtime_error("asynchronous content loading failed to render GUI upload frames");
    }
    const auto pipelineStats = vulkanBackend(app).renderer().pipelineCacheStatistics();
    if (pipelineStats.creations < 2)
        throw std::runtime_error("scene/present creation bypassed the pipeline cache");
    app.reconfigurePresentation(gui);
    const auto resizedPipelineStats = vulkanBackend(app).renderer().pipelineCacheStatistics();
    if (resizedPipelineStats.creations != pipelineStats.creations ||
        (config.outputMode == render::OutputMode::Runtime &&
         resizedPipelineStats.hits <= pipelineStats.hits))
        throw std::runtime_error("compatible resize did not reuse the cached present pipeline");
    if (app.backend_->scenePreparationStatus().state != render::ScenePreparationState::Activated ||
        app.preparedContent_)
    {
        throw std::runtime_error("scene activation did not complete the CPU/GPU handoff");
    }
    bool replacementRejected = false;
    try { app.backend_->beginScenePreparation(app.renderAssets, {}); }
    catch (const std::logic_error&) { replacementRejected = true; }
    app.backend_->cancelScenePreparation();
    if (!replacementRejected || !app.backend_->sceneReady() ||
        !app.renderAssets.materialTemplate(app.demoContent.materialTemplate))
    {
        throw std::runtime_error("preparation request or cancellation destroyed the activated scene");
    }
    // Every render asset type is reachable through the backend-neutral frontend
    // port. Models are expanded here, before crossing that boundary.
    std::array<bool, 6> frontendTypes{};
    std::function<void(const render::ResourceAssetSnapshot&)> verifyFrontend;
    verifyFrontend = [&](const render::ResourceAssetSnapshot& snapshot)
    {
        frontendTypes[snapshot.index()] = true;
        std::visit([&](const auto& source)
        {
            const auto loaded = app.resourcePreparation().prepare(app.assetManager, source.version.handle);
            if (!loaded.accepted() || loaded.disposition != render::ResourcePreparationDisposition::CacheHit ||
                app.resourcePreparation().status(loaded.ticket).state != render::ResourcePreparationState::Ready)
                throw std::runtime_error("frontend resource did not reuse the scene cache");
            app.resourcePreparation().release(loaded.ticket);
            if (source.dependencies)
                for (const auto& dependency : source.dependencies->direct)
                    verifyFrontend(render::resourceSnapshot(dependency));
        }, snapshot);
    };
    const auto sceneMeshes = render::collectModelMeshes(app.assetManager, {app.demoContent.model});
    for (auto mesh : sceneMeshes)
        verifyFrontend(app.assetManager.snapshot(mesh));
    if (!std::all_of(frontendTypes.begin(), frontendTypes.end(), [](bool seen) { return seen; }))
        throw std::runtime_error("frontend preparation did not cover all six render asset types");
    if (!app.renderAssets.shaderProgram(app.demoContent.presentProgram))
        throw std::runtime_error("default scene did not prepare its present program");
    // Loading must warm every referenced material, including currently invisible ones.
    const auto firstFrame = app.makeRenderFrame();
    const auto readyPipelines = vulkanBackend(app).renderer().pipelineCacheStatistics().creations;
    static_cast<void>(vulkanBackend(app).renderer().compileDrawList(firstFrame.renderList, app.renderAssets));
    if (vulkanBackend(app).renderer().pipelineCacheStatistics().creations != readyPipelines ||
        app.backend_->scenePreparationStatus().pipelinesTotal == 0 ||
        app.backend_->scenePreparationStatus().pipelinesCompleted != app.backend_->scenePreparationStatus().pipelinesTotal)
        throw std::runtime_error("scene became ready before material pipelines were warm");

    // Incremental resource admission remains separate from pass-specific prewarming.
    asset::MaterialAsset::CreateInfo pipelineMaterial;
    pipelineMaterial.name = "Incremental AlphaClip pipeline";
    pipelineMaterial.materialTemplate = app.demoContent.materialTemplate;
    pipelineMaterial.renderState.alphaClipEnabled = true;
    pipelineMaterial.renderState.doubleSided = true;
    pipelineMaterial.parameters = {
        {"baseColorFactor", math::Vec4(1.0f)}, {"emissiveFactor", math::Vec3(0.0f)},
        {"metallicFactor", 0.0f}, {"roughnessFactor", 1.0f}};
    pipelineMaterial.textures = {
        {"baseColorTexture", app.demoContent.defaultTexture},
        {"metallicRoughnessTexture", app.demoContent.defaultDataTexture},
        {"normalTexture", app.demoContent.defaultNormalTexture},
        {"occlusionTexture", app.demoContent.defaultDataTexture},
        {"emissiveTexture", app.demoContent.defaultTexture}};
    const auto incrementalMaterial = app.assetManager.createMaterial(pipelineMaterial);
    if (app.resourcePreparation().prewarmPipelines({incrementalMaterial}).accepted())
        throw std::runtime_error("prewarm accepted a nonresident material");
    const auto materialRequest = app.resourcePreparation().prepare(app.assetManager, incrementalMaterial);
    if (!materialRequest.accepted()) throw std::runtime_error(materialRequest.error);
    const auto materialDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!render::resourcePreparationFinished(app.resourcePreparation().status(materialRequest.ticket).state) &&
           std::chrono::steady_clock::now() < materialDeadline)
        app.resourcePreparation().advance();
    if (app.resourcePreparation().status(materialRequest.ticket).state != render::ResourcePreparationState::Ready)
        throw std::runtime_error("incremental material preparation failed");
    app.resourcePreparation().release(materialRequest.ticket);
    const auto beforePrewarm = vulkanBackend(app).renderer().pipelineCacheStatistics().creations;
    const auto prewarm = app.resourcePreparation().prewarmPipelines({incrementalMaterial});
    const auto sharedPrewarm = app.resourcePreparation().prewarmPipelines({incrementalMaterial});
    if (!prewarm.accepted() || !sharedPrewarm.accepted() ||
        vulkanBackend(app).renderer().pipelineCacheStatistics().creations != beforePrewarm)
        throw std::runtime_error("incremental prewarm created pipelines during admission");
    app.resourcePreparation().cancelPipelines(prewarm.ticket);
    app.resourcePreparation().releasePipelines(prewarm.ticket);
    const auto pipelineDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!render::pipelinePreparationFinished(
               app.resourcePreparation().pipelineStatus(sharedPrewarm.ticket).state) &&
           std::chrono::steady_clock::now() < pipelineDeadline)
    {
        app.resourcePreparation().advance();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (app.resourcePreparation().pipelineStatus(sharedPrewarm.ticket).state != render::PipelinePreparationState::Ready ||
        vulkanBackend(app).renderer().pipelineCacheStatistics().creations != beforePrewarm + 1)
        throw std::runtime_error("incremental shared pipeline request failed");
    app.resourcePreparation().releasePipelines(sharedPrewarm.ticket);
    auto warmedFrame = firstFrame;
    auto& draw = warmedFrame.renderList.opaque.front();
    draw.material = incrementalMaterial;
    draw.materialKey = render::makeMaterialKey(draw.material);
    draw.pipelineKey = render::makePipelineVariantKey(pipelineMaterial.materialTemplate, pipelineMaterial.renderState);
    draw.queue = render::renderQueueFor(pipelineMaterial.renderState);
    const auto warmedCreations = vulkanBackend(app).renderer().pipelineCacheStatistics().creations;
    static_cast<void>(vulkanBackend(app).renderer().compileDrawList(warmedFrame.renderList, app.renderAssets));
    if (vulkanBackend(app).renderer().pipelineCacheStatistics().creations != warmedCreations)
        throw std::runtime_error("incremental prewarm did not match draw compilation");
    const auto warmedHit = app.resourcePreparation().prewarmPipelines({incrementalMaterial});
    if (!warmedHit.accepted() || warmedHit.disposition != render::ResourcePreparationDisposition::CacheHit)
        throw std::runtime_error("incremental prewarm did not reuse the completed cache entry");
    app.resourcePreparation().releasePipelines(warmedHit.ticket);

    // Verify App config reaches every material created via scene dependencies.
    const bool mappedParameters = render::hasMemoryProperty(
        config.resourcePreparation.material.parameterMemory, render::MaterialParameterMemory::HostVisible);
    for (auto handle : app.assetManager.materialHandles())
    {
        const auto* gpu = app.renderAssets.tryMaterial(handle);
        if (!gpu) continue;
        const auto& buffer = *gpu->parameterBufferResource();
        if (mappedParameters)
        {
            if (!(buffer.memoryProperties() & rhi::flag(rhi::MemoryProperty::HostVisible)) ||
                (buffer.description().usage & rhi::flag(rhi::BufferUsage::TransferDestination)))
                throw std::runtime_error("renderer ignored the mapped material policy");
        }
        else if (!(buffer.memoryProperties() & rhi::flag(rhi::MemoryProperty::DeviceLocal)) ||
                 !(buffer.description().usage & rhi::flag(rhi::BufferUsage::TransferDestination)))
            throw std::runtime_error("renderer ignored the staging material policy");
    }
    // Incremental texture preparation while the existing scene keeps drawing.
    asset::TextureAsset::CreateInfo incrementalInfo;
    incrementalInfo.name = "Incremental upload during scene rendering";
    incrementalInfo.width = incrementalInfo.height = 1;
    incrementalInfo.format = asset::TextureFormat::RGBA8UNorm;
    incrementalInfo.payload.assign(4, std::byte{0xff});
    const auto incrementalHandle = app.assetManager.createTexture(incrementalInfo);
    auto incremental =
        app.resourcePreparation().prepare(app.assetManager, incrementalHandle);
    if (!incremental.accepted()) throw std::runtime_error(incremental.error);
    const auto incrementalDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (std::chrono::steady_clock::now() < incrementalDeadline)
    {
        app.resourcePreparation().advance();
        app.imguiLayer.beginFrame();
        app.drawGui(gui);
        const auto result = app.backend_->render(app.makeRenderFrame(), app.renderAssets, app.imguiLayer.endFrame());
        if (render::needsResize(result)) app.reconfigurePresentation(gui);
        if (app.resourcePreparation().status(incremental.ticket).state ==
            render::ResourcePreparationState::Ready)
        {
            break;
        }
    }
    if (!app.backend_->sceneReady() || !app.renderAssets.tryTexture(incrementalHandle))
        throw std::runtime_error("incremental texture upload did not preserve the active scene");
    app.resourcePreparation().release(incremental.ticket);
    std::clog << "[Startup] GUI remained active for " << uploadFrames
        << " upload frames; failure, resize and retry passed\n";
    // Replace a live mesh via the same frontend port while retaining the scene
    // setup. Keep draw ranges compatible while the CPU/GPU revisions overlap.
    const auto meshHandle = sceneMeshes.front();
    const auto& oldMesh = app.assetManager.mesh(meshHandle);
    asset::MeshAsset::CreateInfo replacementMesh;
    replacementMesh.name = "Frontend mesh revision";
    replacementMesh.vertices = oldMesh.vertices();
    replacementMesh.indices = oldMesh.indices();
    replacementMesh.submeshes = oldMesh.submeshes();
    replacementMesh.vertices.front().position.x += 0.001f;
    auto oldVertexBuffer = app.renderAssets.mesh(meshHandle).vertexBuffer();
    static_cast<void>(app.assetManager.replaceMesh(meshHandle, asset::MeshAsset(std::move(replacementMesh))));
    const auto meshUpdate = app.resourcePreparation().prepare(app.assetManager, meshHandle);
    if (!meshUpdate.accepted()) throw std::runtime_error(meshUpdate.error);
    const auto meshDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    bool meshReady = false;
    while (std::chrono::steady_clock::now() < meshDeadline)
    {
        app.resourcePreparation().advance();
        const auto status = app.resourcePreparation().status(meshUpdate.ticket);
        if (status.state == render::ResourcePreparationState::Failed)
            throw std::runtime_error(status.error);
        app.imguiLayer.beginFrame();
        app.drawGui(gui);
        if (render::needsResize(
                app.backend_->render(app.makeRenderFrame(), app.renderAssets, app.imguiLayer.endFrame())))
            app.reconfigurePresentation(gui);
        if (status.state == render::ResourcePreparationState::Ready)
        {
            meshReady = true;
            break;
        }
    }
    if (!meshReady || !app.backend_->sceneReady() ||
        app.renderAssets.mesh(meshHandle).vertexBuffer() == oldVertexBuffer)
        throw std::runtime_error("frontend mesh revision did not replace the live GPU buffer");
    app.resourcePreparation().release(meshUpdate.ticket);
    // BufferRef retains the retired allocation. Drop this test-only snapshot
    // before the explicit App cleanup destroys the Vulkan allocator below.
    oldVertexBuffer.reset();
    asset::TextureAssetHandle editorPreviewTexture{};
    const std::vector<render::RenderCandidate> previewCandidates =
        render::SceneRenderExtractor{}.extract(app.scene, app.assetManager);
    for (const render::RenderCandidate& candidate : previewCandidates)
    {
        const asset::MaterialAsset& material =
            app.assetManager.material(candidate.material);
        const auto texture = std::find_if(
            material.textures().begin(),
            material.textures().end(),
            [&](asset::TextureAssetHandle handle)
            {
                return app.renderAssets.tryTexture(handle) != nullptr &&
                    app.textureImports.find(handle) != nullptr;
            });
        if (texture != material.textures().end())
        {
            editorPreviewTexture = *texture;
            break;
        }
    }
    if (!editorPreviewTexture)
    {
        throw std::runtime_error(
            "render test found no uploaded source-backed texture");
    }
    // Scene publication records the same domain/version used by standalone requests,
    // even after the prepared AssetManager has been moved into App.
    auto cached = app.resourcePreparation().prepare(app.assetManager, editorPreviewTexture);
    if (!cached.accepted() ||
        cached.disposition != render::ResourcePreparationDisposition::CacheHit)
    {
        throw std::runtime_error("scene texture did not participate in versioned cache reuse");
    }
    app.resourcePreparation().release(cached.ticket);
    auto oldView = app.renderAssets.texture(editorPreviewTexture).view();
    const auto oldPreview = app.guiRenderBridge.preview(editorPreviewTexture);
    struct MaterialBindingBeforeUpdate
    {
        asset::MaterialAssetHandle handle;
        rhi::BufferRef parameters;
        rhi::BindingSetRef descriptor;
    };
    std::vector<MaterialBindingBeforeUpdate> oldBindings;
    for (const auto& candidate : previewCandidates)
    {
        const auto& textures = app.assetManager.material(candidate.material).textures();
        if (std::find(textures.begin(), textures.end(), editorPreviewTexture) != textures.end())
        {
            const auto& gpu = app.renderAssets.material(candidate.material);
            oldBindings.push_back({candidate.material, gpu.parameterBuffer(), gpu.descriptorSet()});
        }
    }
    auto updateInfo = cloneTextureCreateInfo(app.assetManager.texture(editorPreviewTexture),
                                             "Versioned scene texture replacement");
    static_cast<void>(app.assetManager.replaceTexture(editorPreviewTexture,
                                                      asset::TextureAsset(std::move(updateInfo))));
    const auto update = app.resourcePreparation().prepare(app.assetManager, editorPreviewTexture);
    if (!update.accepted())
    {
        throw std::runtime_error(update.error);
    }
    const auto updateDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    bool updateReady = false;
    while (std::chrono::steady_clock::now() < updateDeadline)
    {
        app.resourcePreparation().advance();
        // GUI refresh is automatic; this path deliberately does not call invalidatePreview.
        const auto updatedPreview = app.guiRenderBridge.preview(editorPreviewTexture);
        if (!updatedPreview)
        {
            throw std::runtime_error("updated texture preview disappeared");
        }
        app.imguiLayer.beginFrame();
        app.drawGui(gui);
        ImGui::Begin("Versioned texture update test");
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(updatedPreview.textureId)),
                     ImVec2(32, 32));
        ImGui::End();
        const auto drawResult =
            app.backend_->render(app.makeRenderFrame(), app.renderAssets, app.imguiLayer.endFrame());
        if (render::needsResize(drawResult))
        {
            app.reconfigurePresentation(gui);
        }
        const auto state = app.resourcePreparation().status(update.ticket);
        if (state.state == render::ResourcePreparationState::Failed)
        {
            throw std::runtime_error(state.error);
        }
        if (state.state == render::ResourcePreparationState::Ready)
        {
            updateReady = true;
            break;
        }
    }
    if (!updateReady || app.renderAssets.texture(editorPreviewTexture).view() == oldView)
    {
        throw std::runtime_error("versioned scene texture was not replaced");
    }
    for (const auto& before : oldBindings)
    {
        const auto& gpu = app.renderAssets.material(before.handle);
        if (gpu.parameterBuffer() != before.parameters || gpu.descriptorSet() == before.descriptor)
            throw std::runtime_error("live texture update copied parameters or reused a published set");
    }
    if (app.guiRenderBridge.preview(editorPreviewTexture).textureId == oldPreview.textureId)
        throw std::runtime_error("live preview update reused its old descriptor");
    app.resourcePreparation().release(update.ticket);
    // Test snapshots now own RHI resources; release them before App destroys its device.
    oldBindings.clear();
    oldView.reset();
    validateGpuTextureReplacement(vulkanBackend(app).renderer(), app.assetManager,
                                  app.renderAssets, editorPreviewTexture);
    if (config.outputMode == render::OutputMode::Editor)
    {
        const importer::texture::TextureImportRecord* before =
            app.textureImports.find(editorPreviewTexture);
        if (before == nullptr)
        {
            throw std::runtime_error(
                "Editor texture reimport test requires source provenance");
        }
        const uint64_t previousRevision = before->revision;
        importer::texture::TextureImportSettings asynchronousSettings = before->settings;
        asynchronousSettings.basis.encoding = importer::texture::KtxPayloadEncoding::Uastc;
        asynchronousSettings.basis.uastcQualityLevel = 0;
        asynchronousSettings.zstdLevel = 0;
        asynchronousSettings.transcodeFormat = asset::TextureFormat::BC7UNorm;
        app.reimports_.enqueue(importer::texture::TextureReimportRequest{
            editorPreviewTexture,
            std::move(asynchronousSettings)});
        app.processPendingTextureReimport();

        const importer::texture::TextureImportRecord* started =
            app.textureImports.find(editorPreviewTexture);
        if (started == nullptr || !started->reimporting ||
            started->revision != previousRevision)
        {
            throw std::runtime_error(
                "Editor texture reimport did not enter its asynchronous cooking state");
        }

        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (std::chrono::steady_clock::now() < deadline)
        {
            app.resourcePreparation().advance();
            app.processPendingTextureReimport();
            const importer::texture::TextureImportRecord* current =
                app.textureImports.find(editorPreviewTexture);
            if (current == nullptr || !current->reimporting)
            {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        const importer::texture::TextureImportRecord* after =
            app.textureImports.find(editorPreviewTexture);
        if (after == nullptr || after->revision != previousRevision + 1 ||
            !after->lastError.empty() ||
            !std::filesystem::is_regular_file(after->cookedPath))
        {
            throw std::runtime_error(
                "Editor texture reimport did not commit KTX2, CPU asset, and GPU asset together");
        }
        const auto committed = app.assetManager.snapshot(editorPreviewTexture);
        if (app.renderAssets.inspectPreparation(render::preparationTarget(app.renderAssets, committed)).resident != committed.version.contentRevision)
            throw std::runtime_error("reimport CPU/GPU revisions diverged");

        // Inject an already cooked candidate to control cancellation and final-file
        // installation failures without relying on encoder or GPU timing.
        const auto finalPath = after->cookedPath;
        const auto originalVersion = app.assetManager.version(editorPreviewTexture);
        const auto originalView = app.renderAssets.texture(editorPreviewTexture).view();
        const auto importRevision = after->revision;
        const auto readBytes = [](const std::filesystem::path& path) {
            std::ifstream stream(path, std::ios::binary);
            return std::vector<char>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        };
        const auto originalFile = readBytes(finalPath);
        const auto stagePath = finalPath.parent_path() / "rubia-reimport-failure-test.ktx2";
        const auto blockerPath = finalPath.parent_path() / "rubia-reimport-parent-blocker.tmp";
        const auto inject = [&](bool badDestination) {
            editor::TextureReimportQueue::PreparedTextureReimport candidate;
            candidate.request = {editorPreviewTexture, app.textureImports.find(editorPreviewTexture)->settings};
            candidate.record = *app.textureImports.find(editorPreviewTexture);
            candidate.baseVersion = app.assetManager.version(editorPreviewTexture);
            candidate.domain = app.assetManager.domain();
            candidate.replacementAsset = asset::TextureAsset(cloneTextureCreateInfo(app.assetManager.texture(editorPreviewTexture), "candidate only"));
            candidate.stagedPath = stagePath;
            { std::ofstream file(stagePath, std::ios::binary); file << "candidate"; }
            if (badDestination)
            {
                { std::ofstream file(blockerPath); file << "parent is a file"; }
                candidate.record.cookedPath = blockerPath / "cannot-install.ktx2";
            }
            app.reimports_.activeTextureReimport_ = editorPreviewTexture;
            app.reimports_.activeTextureReimportStagedPath_ = stagePath;
            app.textureImports.markStarted(editorPreviewTexture);
            std::promise<editor::TextureReimportQueue::PreparedTextureReimport> promise;
            app.reimports_.textureReimportFuture_ = promise.get_future();
            promise.set_value(std::move(candidate));
            app.processPendingTextureReimport(); // Stage CPU candidate without changing registry.
            app.processPendingTextureReimport(); // Admit and attach publication transaction.
            if (!app.reimports_.textureReimportTransaction_ || !app.assetManager.isCurrent(originalVersion) ||
                app.renderAssets.texture(editorPreviewTexture).view() != originalView || readBytes(finalPath) != originalFile)
                throw std::runtime_error("reimport exposed candidate content before publication");
        };
        inject(false);
        app.discardTextureReimport();
        app.resourcePreparation().advance();
        if (std::filesystem::exists(stagePath) || !app.assetManager.isCurrent(originalVersion) ||
            app.renderAssets.texture(editorPreviewTexture).view() != originalView || readBytes(finalPath) != originalFile)
            throw std::runtime_error("cancelled reimport changed live CPU/GPU/file state");
        inject(true);
        const auto failureDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (app.reimports_.textureReimportTransaction_ && std::chrono::steady_clock::now() < failureDeadline)
        {
            app.resourcePreparation().advance();
            app.processPendingTextureReimport();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        auto failed = app.textureImports.find(editorPreviewTexture);
        if (app.reimports_.textureReimportTransaction_ || failed->reimporting || failed->lastError.empty() ||
            failed->revision != importRevision || std::filesystem::exists(stagePath) ||
            !app.assetManager.isCurrent(originalVersion) || app.renderAssets.texture(editorPreviewTexture).view() != originalView ||
            readBytes(finalPath) != originalFile)
            throw std::runtime_error("failed reimport file installation changed committed content");
        std::filesystem::remove(blockerPath);

        // Force failure AFTER file.install(): another texture changes a material
        // binding captured by this candidate. Its failed GPU publication must restore disk.
        inject(false);
        app.resourcePreparation().advance(); // Capture/dispatch only; cannot publish this job yet.
        asset::TextureAssetHandle sibling;
        for (auto materialHandle : app.assetManager.materialHandles())
        {
            const auto& textures = app.assetManager.material(materialHandle).textures();
            if (!app.renderAssets.tryMaterial(materialHandle) ||
                std::find(textures.begin(), textures.end(), editorPreviewTexture) == textures.end()) continue;
            for (auto textureHandle : textures)
                if (textureHandle != editorPreviewTexture) { sibling = textureHandle; break; }
            if (sibling) break;
        }
        if (!sibling) throw std::runtime_error("reimport rollback fixture has no shared material");
        static_cast<void>(app.assetManager.replaceTexture(sibling,
            asset::TextureAsset(cloneTextureCreateInfo(app.assetManager.texture(sibling), "concurrent binding update"))));
        auto target = render::preparationTarget(app.renderAssets, app.assetManager.snapshot(sibling));
        auto siblingImage = app.renderAssets.texture(sibling).snapshot();
        auto bindings = app.renderAssets.captureTextureRebind(sibling, target.revision);
        const rhi::vulkan::VulkanResourceDevice rebindDevice(vulkanBackend(app).context().device());
        render::RenderAssetStore::buildTextureRebind(rebindDevice, *bindings, siblingImage);
        render::RetirementBatch retired;
        app.renderAssets.acceptPreparation(target);
        app.renderAssets.publishPreparedTexture(retired, target, std::move(siblingImage), std::move(bindings));
        const auto rollbackDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (app.reimports_.textureReimportTransaction_ && std::chrono::steady_clock::now() < rollbackDeadline)
        {
            app.resourcePreparation().advance();
            app.processPendingTextureReimport();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        failed = app.textureImports.find(editorPreviewTexture);
        if (app.reimports_.textureReimportTransaction_ || failed->lastError.find("bindings changed") == std::string::npos ||
            !app.assetManager.isCurrent(originalVersion) || app.renderAssets.texture(editorPreviewTexture).view() != originalView ||
            readBytes(finalPath) != originalFile || std::filesystem::exists(stagePath))
            throw std::runtime_error("GPU publication failure did not roll back installed KTX2");
        if (app.backend_) app.backend_->waitIdle(); // Test owns the manually replaced sibling bindings.
        retired.clear();
    }
    try
    {
        if (config.outputMode == render::OutputMode::Editor)
        {
            const render::ApplicationGuiTexture smokeTexturePreview =
                app.guiRenderBridge.preview(
                editorPreviewTexture);
            if (!smokeTexturePreview)
            {
                throw std::runtime_error(
                    "Editor texture preview registration failed");
            }
        }

        uint32_t renderedFrames = 0;
        uint32_t renderAttempts = 0;
        uint32_t lastRenderedSlot = 0;
        uint32_t acquireRetries = 0;
        uint32_t submittedResizeFrames = 0;
        bool validatedDrawList = false;
        const auto renderDeadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (renderedFrames < 3)
        {
            if (++renderAttempts > 32 || std::chrono::steady_clock::now() >= renderDeadline)
                throw std::runtime_error("hidden render test did not complete three frames after swapchain retries");
            app.window.pollEvents();
            app.imguiLayer.beginFrame();
            app.drawGui(gui);
            if (config.outputMode == render::OutputMode::Editor)
            {
                const render::ApplicationGuiTexture smokeTexturePreview =
                    app.guiRenderBridge.preview(
                        editorPreviewTexture);
                ImGui::Begin("Texture Preview Smoke Test");
                ImGui::Image(
                    ImTextureRef(static_cast<ImTextureID>(
                        smokeTexturePreview.textureId)),
                    ImVec2(16.0f, 16.0f));
                ImGui::End();
            }
            const render::GuiOverlay* uiDrawData = app.imguiLayer.endFrame();

            const render::RenderFrame renderFrame = app.makeRenderFrame();
            validateRenderFrame(renderFrame);

            if (!validatedDrawList)
            {
                validateVulkanDrawListCompilation(
                    renderFrame,
                    app.renderAssets, vulkanBackend(app).renderer());
                std::clog
                    << "[Render] Visible submesh draws="
                    << renderFrame.renderList.size()
                    << '\n';
                validatedDrawList = true;
            }
            const uint32_t renderSlot = vulkanBackend(app).renderer().currentFrameIndex();
            const auto result = app.backend_->render(renderFrame, app.renderAssets, uiDrawData);
            if (render::wasSubmitted(result))
            {
                lastRenderedSlot = renderSlot;
                ++renderedFrames;
                if (render::needsResize(result)) ++submittedResizeFrames;
                // Capture the last submitted offscreen target below before any
                // recreation replaces it. No fourth frame needs this swapchain.
                if (renderedFrames == 3) break;
            }
            else
            {
                ++acquireRetries;
            }
            if (render::needsResize(result) || renderedFrames == 1)
            {
                // Hidden surfaces can be SUBOPTIMAL even after a successful
                // submit. Rebuild registrations and obtain a fresh GUI overlay
                // next attempt. The first submitted frame also forces a resize.
                app.reconfigurePresentation(gui);
            }
        }
        const auto framebuffer = app.window.framebufferExtent();
        const auto swapchain = app.backend_->extent();
        std::clog << "[Render] Submitted frames=" << renderedFrames
                  << ", acquire retries=" << acquireRetries
                  << ", submitted resize frames=" << submittedResizeFrames
                  << ", framebuffer=" << framebuffer.width << 'x' << framebuffer.height
                  << ", swapchain=" << swapchain.width << 'x' << swapchain.height << '\n';
        if (config.outputMode == render::OutputMode::Editor)
        {
            const auto capture = vulkanBackend(app).renderer().captureEditorViewport(lastRenderedSlot);
            const size_t pixelCount = static_cast<size_t>(capture.width) * capture.height;
            if (pixelCount == 0 || capture.rgba.size() != pixelCount * 4)
                throw std::runtime_error("editor smoke readback has invalid dimensions");
            size_t differentPixels = 0;
            for (size_t i = 4; i < capture.rgba.size(); i += 4)
            {
                if (capture.rgba[i] != capture.rgba[0] ||
                    capture.rgba[i + 1] != capture.rgba[1] ||
                    capture.rgba[i + 2] != capture.rgba[2])
                    ++differentPixels;
            }
            if (differentPixels < std::min<size_t>(64, pixelCount / 100 + 1))
                throw std::runtime_error("editor smoke rendered an empty or constant-color scene");
        }
    }
    catch (...)
    {
        if (app.backend_) app.backend_->waitIdle();
        gui.detach();
        app.cleanup();
        throw;
    }
    if (app.backend_) app.backend_->waitIdle();
    gui.detach();
    app.cleanup();
}

} // namespace test
} // namespace rubia
