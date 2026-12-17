#include "inspectors/TextureInspector.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "inspectors/InspectorWidgets.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>

namespace rubia::editor
{
namespace
{

[[nodiscard]] const char* textureFormatName(asset::TextureFormat format) noexcept
{
    switch (format)
    {
    case asset::TextureFormat::Undefined:    return "Undefined";
    case asset::TextureFormat::R8UNorm:      return "R8 UNorm";
    case asset::TextureFormat::RG8UNorm:     return "RG8 UNorm";
    case asset::TextureFormat::RGBA8UNorm:   return "RGBA8 UNorm";
    case asset::TextureFormat::RGBA16Float:  return "RGBA16F";
    case asset::TextureFormat::RGBA32Float:  return "RGBA32F";
    case asset::TextureFormat::BC1RGBUNorm:  return "BC1 RGB";
    case asset::TextureFormat::BC1RGBAUNorm: return "BC1 RGBA";
    case asset::TextureFormat::BC2UNorm:     return "BC2";
    case asset::TextureFormat::BC3UNorm:     return "BC3 RGBA";
    case asset::TextureFormat::BC4UNorm:     return "BC4 R";
    case asset::TextureFormat::BC4SNorm:     return "BC4 R SNorm";
    case asset::TextureFormat::BC5UNorm:     return "BC5 RG";
    case asset::TextureFormat::BC5SNorm:     return "BC5 RG SNorm";
    case asset::TextureFormat::BC6HUFloat:   return "BC6H UF";
    case asset::TextureFormat::BC6HSFloat:   return "BC6H SF";
    case asset::TextureFormat::BC7UNorm:     return "BC7 RGBA";
    }
    return "Unknown";
}

[[nodiscard]] std::string byteSizeName(std::size_t byteSize)
{
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = kKiB * 1024.0;
    char text[64]{};
    if (static_cast<double>(byteSize) >= kMiB)
    {
        std::snprintf(text, sizeof(text), "%.2f MiB", static_cast<double>(byteSize) / kMiB);
    }
    else if (static_cast<double>(byteSize) >= kKiB)
    {
        std::snprintf(text, sizeof(text), "%.2f KiB", static_cast<double>(byteSize) / kKiB);
    }
    else
    {
        std::snprintf(text, sizeof(text), "%zu B", byteSize);
    }
    return text;
}

template <typename Enum, std::size_t Size>
bool drawEnumCombo(const char* label,
                   const char* id,
                   Enum& value,
                   const std::array<std::pair<Enum, const char*>, Size>& options)
{
    const auto current = std::find_if(
        options.begin(), options.end(),
        [&](const auto& option) { return option.first == value; });
    const char* preview = current == options.end() ? "Unknown" : current->second;

    if (!widgets::beginPropertyRow(label, true))
    {
        return false;
    }

    bool changed = false;
    if (ImGui::BeginCombo(id, preview))
    {
        for (const auto& option : options)
        {
            const bool selected = option.first == value;
            if (ImGui::Selectable(option.second, selected))
            {
                value = option.first;
                changed = true;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    widgets::endPropertyRow();
    return changed;
}

bool drawCheckbox(const char* label, const char* id, bool& value)
{
    if (!widgets::beginPropertyRow(label, true))
    {
        return false;
    }
    const bool changed = ImGui::Checkbox(id, &value);
    widgets::endPropertyRow();
    return changed;
}

bool drawUIntSlider(const char* label, const char* id, uint32_t& value, int minimum, int maximum)
{
    int editable = static_cast<int>(value);
    if (!widgets::beginPropertyRow(label, true))
    {
        return false;
    }
    ImGui::PushFont(editorFontMono(), 0.0f);
    const bool changed = ImGui::SliderInt(id, &editable, minimum, maximum);
    ImGui::PopFont();
    widgets::endPropertyRow();
    if (changed)
    {
        value = static_cast<uint32_t>(editable);
    }
    return changed;
}

void drawValidationMessage(const char* message)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.56f, 0.30f, 1.0f));
    ImGui::TextWrapped("%s", message);
    ImGui::PopStyleColor();
}

constexpr std::array transferFunctions{
    std::pair{asset::TextureColorSpace::Linear, "Linear"},
    std::pair{asset::TextureColorSpace::Srgb, "sRGB"}};

constexpr std::array payloadEncodings{
    std::pair{importer::texture::KtxPayloadEncoding::Uncompressed, "Uncompressed"},
    std::pair{importer::texture::KtxPayloadEncoding::Etc1s, "ETC1S"},
    std::pair{importer::texture::KtxPayloadEncoding::Uastc, "UASTC"}};

constexpr std::array mipFilters{
    std::pair{importer::texture::TextureMipFilter::Box, "Box"},
    std::pair{importer::texture::TextureMipFilter::Triangle, "Triangle"},
    std::pair{importer::texture::TextureMipFilter::CubicBSpline, "Cubic B-Spline"},
    std::pair{importer::texture::TextureMipFilter::CatmullRom, "Catmull-Rom"},
    std::pair{importer::texture::TextureMipFilter::Mitchell, "Mitchell"},
    std::pair{importer::texture::TextureMipFilter::Point, "Point"}};

constexpr std::array mipEdgeModes{
    std::pair{importer::texture::TextureMipEdgeMode::Clamp, "Clamp"},
    std::pair{importer::texture::TextureMipEdgeMode::Reflect, "Reflect"},
    std::pair{importer::texture::TextureMipEdgeMode::Wrap, "Wrap"},
    std::pair{importer::texture::TextureMipEdgeMode::Zero, "Zero"}};

constexpr std::array transcodeFormats{
    std::pair{asset::TextureFormat::BC1RGBUNorm, "BC1 RGB"},
    std::pair{asset::TextureFormat::BC3UNorm, "BC3 RGBA"},
    std::pair{asset::TextureFormat::BC4UNorm, "BC4 R"},
    std::pair{asset::TextureFormat::BC5UNorm, "BC5 RG"},
    std::pair{asset::TextureFormat::BC7UNorm, "BC7 RGBA"}};

} // namespace

TextureInspector::ImportDraft& TextureInspector::draftFor(
    asset::TextureAssetHandle target,
    const asset::TextureAsset& texture,
    const importer::texture::TextureImportRecord* importRecord)
{
    const uint64_t key =
        (static_cast<uint64_t>(target.generation) << 32u) | static_cast<uint64_t>(target.index);
    ImportDraft& draft = importDrafts_[key];
    if (!draft.initialized)
    {
        draft.initialized = true;
        if (importRecord != nullptr)
        {
            const importer::texture::TextureImportSettings& settings = importRecord->settings;
            draft.transferFunction = settings.colorSpace;
            draft.payloadEncoding = settings.basis.encoding;
            draft.generateMipmaps = settings.generateMipmaps;
            draft.mipFilter = settings.mipFilter;
            draft.mipEdgeMode = settings.mipEdgeMode;
            draft.normalMap = settings.basis.normalMap;
            std::snprintf(draft.inputSwizzle.data(), draft.inputSwizzle.size(),
                          "%s", settings.basis.inputSwizzle.c_str());
            draft.threadCount = settings.basis.threadCount;
            draft.etc1sCompressionLevel = settings.basis.etc1sCompressionLevel;
            draft.etc1sQualityLevel = settings.basis.etc1sQualityLevel;
            draft.uastcQualityLevel = settings.basis.uastcQualityLevel;
            draft.uastcRdo = settings.basis.uastcRdo;
            draft.uastcRdoQualityScalar = settings.basis.uastcRdoQualityScalar;
            draft.uastcRdoDictionarySize = settings.basis.uastcRdoDictionarySize;
            draft.zstdLevel = settings.zstdLevel;
            draft.transcodeFormat = settings.transcodeFormat;
            draft.highQualityTranscode = settings.highQualityTranscode;
            return draft;
        }

        draft.transferFunction = texture.colorSpace();
        const auto supportedTarget = std::find_if(
            transcodeFormats.begin(), transcodeFormats.end(),
            [&](const auto& option) { return option.first == texture.format(); });
        if (supportedTarget != transcodeFormats.end())
        {
            draft.transcodeFormat = texture.format();
        }
    }
    return draft;
}

std::optional<importer::texture::TextureReimportRequest> TextureInspector::draw(
    const asset::AssetManager& assets,
    render::ApplicationGuiRenderBridge& texturePreviews,
    const importer::texture::TextureImportRegistry* textureImports,
    asset::TextureAssetHandle target)
{
    using namespace widgets;

    if (!assets.contains(target))
    {
        ImGui::TextDisabled("TextureAsset selection is no longer valid");
        return std::nullopt;
    }

    const asset::TextureAsset& texture = assets.texture(target);
    const importer::texture::TextureImportRecord* importRecord =
        textureImports == nullptr ? nullptr : textureImports->find(target);
    ImportDraft& draft = draftFor(target, texture, importRecord);

    const char* name = displayName(texture.name(), "Unnamed Texture");
    static_cast<void>(drawInspectorHeader("TEX", ImVec4(0.42f, 0.78f, 0.58f, 1.0f), name, false));

    // Compact preview + key metrics
    drawTextureImage(texturePreviews, target, texture, ImGui::GetContentRegionAvail().x, 190.0f);

    if (editorSectionHeader("Texture Info", true))
    {
        if (beginPropertyGrid("##TexInfoGrid", 0.38f))
        {
            const std::string dimensions =
                std::to_string(texture.width()) + " x " + std::to_string(texture.height());
            drawMonoProperty("Dimensions", dimensions.c_str());
            drawMonoProperty("Format", textureFormatName(texture.format()));
            drawMonoProperty("Transfer",
                             texture.colorSpace() == asset::TextureColorSpace::Srgb ? "sRGB" : "Linear");
            drawProperty("Mip Levels", static_cast<uint32_t>(texture.mipLevels().size()));
            drawMonoProperty("CPU Payload", byteSizeName(texture.payload().size()).c_str());
            if (importRecord != nullptr)
            {
                drawMonoProperty("Revision", std::to_string(importRecord->revision).c_str());
                drawMonoProperty("Source", importRecord->sourcePath.filename().string().c_str());
            }
            endPropertyGrid();
        }
    }

    if (importRecord != nullptr)
    {
        if (importRecord->reimporting)
        {
            ImGui::TextDisabled("Cooking and importing KTX2 in background...");
        }
        if (!importRecord->lastError.empty())
        {
            drawValidationMessage(importRecord->lastError.c_str());
        }
    }
    else
    {
        ImGui::TextDisabled("No source import record (read-only).");
    }

    if (editorSectionHeader("Import Settings", importRecord != nullptr))
    {
        if (beginPropertyGrid("##TexImportGrid", 0.42f))
        {
            drawEnumCombo("Transfer", "##TextureTransferFunction", draft.transferFunction, transferFunctions);
            drawEnumCombo("Encoding", "##TexturePayloadEncoding", draft.payloadEncoding, payloadEncodings);
            drawCheckbox("Gen Mips", "##TextureGenerateMips", draft.generateMipmaps);
            if (draft.generateMipmaps)
            {
                drawEnumCombo("Mip Filter", "##TextureMipFilter", draft.mipFilter, mipFilters);
                drawEnumCombo("Mip Edge", "##TextureMipEdge", draft.mipEdgeMode, mipEdgeModes);
            }

            const bool normalMapChanged = drawCheckbox("Normal Map", "##TextureNormalMap", draft.normalMap);
            if (normalMapChanged && draft.normalMap)
            {
                draft.transferFunction = asset::TextureColorSpace::Linear;
                draft.transcodeFormat = asset::TextureFormat::BC5UNorm;
            }
            if (beginPropertyRow("Swizzle", true))
            {
                ImGui::PushFont(editorFontMono(), 0.0f);
                ImGui::InputText("##TextureInputSwizzle", draft.inputSwizzle.data(), draft.inputSwizzle.size());
                ImGui::PopFont();
                endPropertyRow();
            }
            drawUIntSlider("Threads", "##TextureThreads", draft.threadCount, 1, 64);

            if (draft.payloadEncoding == importer::texture::KtxPayloadEncoding::Etc1s)
            {
                drawUIntSlider("ETC1S Level", "##TextureEtc1sLevel", draft.etc1sCompressionLevel, 0, 6);
                drawUIntSlider("ETC1S Quality", "##TextureEtc1sQuality", draft.etc1sQualityLevel, 1, 255);
            }
            else if (draft.payloadEncoding == importer::texture::KtxPayloadEncoding::Uastc)
            {
                drawUIntSlider("UASTC Quality", "##TextureUastcQuality", draft.uastcQualityLevel, 0, 4);
                drawCheckbox("UASTC RDO", "##TextureUastcRdo", draft.uastcRdo);
                if (draft.uastcRdo)
                {
                    if (beginPropertyRow("RDO Scalar", true))
                    {
                        ImGui::PushFont(editorFontMono(), 0.0f);
                        ImGui::SliderFloat("##TextureUastcRdoScalar", &draft.uastcRdoQualityScalar,
                                           0.001f, 50.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                        ImGui::PopFont();
                        endPropertyRow();
                    }
                    drawUIntSlider("RDO Dict", "##TextureUastcRdoDictionary",
                                   draft.uastcRdoDictionarySize, 64, 65536);
                }
            }

            const bool zstdAvailable =
                draft.payloadEncoding != importer::texture::KtxPayloadEncoding::Etc1s;
            ImGui::BeginDisabled(!zstdAvailable);
            drawUIntSlider("Zstd Level", "##TextureZstdLevel", draft.zstdLevel, 0, 22);
            ImGui::EndDisabled();

            endPropertyGrid();
        }
    }

    const bool requiresTranscode =
        draft.payloadEncoding != importer::texture::KtxPayloadEncoding::Uncompressed;
    if (editorSectionHeader("Runtime Transcode", requiresTranscode))
    {
        if (beginPropertyGrid("##TexTranscodeGrid", 0.42f))
        {
            ImGui::BeginDisabled(!requiresTranscode);
            drawEnumCombo("Format", "##TextureTranscodeFormat", draft.transcodeFormat, transcodeFormats);
            drawCheckbox("High Quality", "##TextureHighQualityTranscode", draft.highQualityTranscode);
            ImGui::EndDisabled();
            endPropertyGrid();
        }
    }

    bool invalidSettings = false;
    if (draft.normalMap && draft.transferFunction == asset::TextureColorSpace::Srgb)
    {
        invalidSettings = true;
        drawValidationMessage("Normal-map encoding requires Linear data.");
    }
    if (requiresTranscode &&
        draft.transferFunction == asset::TextureColorSpace::Srgb &&
        (draft.transcodeFormat == asset::TextureFormat::BC4UNorm ||
         draft.transcodeFormat == asset::TextureFormat::BC5UNorm))
    {
        invalidSettings = true;
        drawValidationMessage("BC4/BC5 have no sRGB representation; choose Linear or another format.");
    }
    if (draft.inputSwizzle[0] != '\0')
    {
        const std::string swizzle(draft.inputSwizzle.data());
        if (swizzle.size() != 4 || swizzle.find_first_not_of("rgba01") != std::string::npos)
        {
            invalidSettings = true;
            drawValidationMessage("Input swizzle must contain exactly 4 rgba01 components.");
        }
    }

    ImGui::Spacing();
    const bool reimporting = importRecord != nullptr && importRecord->reimporting;
    ImGui::BeginDisabled(importRecord == nullptr || invalidSettings || reimporting);
    const bool reimport = editorButton(reimporting ? "Cooking..." : "Reimport", ImVec2(-1.0f, 0.0f), true);
    ImGui::EndDisabled();
    if (!reimport)
    {
        return std::nullopt;
    }

    importer::texture::TextureImportSettings settings{};
    settings.colorSpace = draft.transferFunction;
    settings.generateMipmaps = draft.generateMipmaps;
    settings.mipFilter = draft.mipFilter;
    settings.mipEdgeMode = draft.mipEdgeMode;
    settings.basis.encoding = draft.payloadEncoding;
    settings.basis.threadCount = draft.threadCount;
    settings.basis.inputSwizzle = draft.inputSwizzle.data();
    settings.basis.normalMap = draft.normalMap;
    settings.basis.etc1sCompressionLevel = draft.etc1sCompressionLevel;
    settings.basis.etc1sQualityLevel = draft.etc1sQualityLevel;
    settings.basis.uastcQualityLevel = draft.uastcQualityLevel;
    settings.basis.uastcRdo = draft.uastcRdo;
    settings.basis.uastcRdoQualityScalar = draft.uastcRdoQualityScalar;
    settings.basis.uastcRdoDictionarySize = draft.uastcRdoDictionarySize;
    settings.zstdLevel = draft.zstdLevel;
    settings.transcodeFormat = draft.transcodeFormat;
    settings.highQualityTranscode = draft.highQualityTranscode;
    return importer::texture::TextureReimportRequest{target, std::move(settings)};
}

} // namespace rubia::editor
