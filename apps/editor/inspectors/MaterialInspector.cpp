#include "inspectors/MaterialInspector.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "inspectors/InspectorWidgets.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"
#include "render/PipelineVariantKey.hpp"
#include "render/RenderQueue.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace rubia::editor
{
namespace
{

[[nodiscard]] const char* materialValueTypeName(asset::MaterialValueType type) noexcept
{
    switch (type)
    {
    case asset::MaterialValueType::Float:   return "Float";
    case asset::MaterialValueType::Float2:  return "Float2";
    case asset::MaterialValueType::Float3:  return "Float3";
    case asset::MaterialValueType::Float4:  return "Float4";
    case asset::MaterialValueType::Matrix4: return "Matrix4";
    case asset::MaterialValueType::Int:     return "Int";
    case asset::MaterialValueType::UInt:    return "UInt";
    case asset::MaterialValueType::Bool:    return "Bool";
    }
    return "Unknown";
}

[[nodiscard]] const char* shaderStageName(asset::ShaderStage stage) noexcept
{
    switch (stage)
    {
    case asset::ShaderStage::Vertex:   return "VS";
    case asset::ShaderStage::Fragment: return "PS";
    case asset::ShaderStage::Compute:  return "CS";
    }
    return "?";
}

[[nodiscard]] const char* renderQueueName(render::RenderQueue queue) noexcept
{
    switch (queue)
    {
    case render::RenderQueue::Opaque:      return "Opaque";
    case render::RenderQueue::AlphaClip:   return "Alpha Clip";
    case render::RenderQueue::Transparent: return "Transparent";
    }
    return "Unknown";
}

[[nodiscard]] const char* depthCompareName(asset::DepthCompare compare) noexcept
{
    switch (compare)
    {
    case asset::DepthCompare::Never:        return "Never";
    case asset::DepthCompare::Less:         return "Less";
    case asset::DepthCompare::Equal:        return "Equal";
    case asset::DepthCompare::LessEqual:    return "LessEqual";
    case asset::DepthCompare::Greater:      return "Greater";
    case asset::DepthCompare::NotEqual:     return "NotEqual";
    case asset::DepthCompare::GreaterEqual: return "GreaterEqual";
    case asset::DepthCompare::Always:       return "Always";
    }
    return "Unknown";
}

[[nodiscard]] const char* blendModeName(render::PipelineBlendMode mode) noexcept
{
    switch (mode)
    {
    case render::PipelineBlendMode::Disabled: return "Off";
    case render::PipelineBlendMode::Alpha:    return "Alpha";
    }
    return "Unknown";
}

[[nodiscard]] const char* cullModeName(render::PipelineCullMode mode) noexcept
{
    switch (mode)
    {
    case render::PipelineCullMode::None:  return "None";
    case render::PipelineCullMode::Front: return "Front";
    case render::PipelineCullMode::Back:  return "Back";
    }
    return "Unknown";
}

void drawMaterialParameterValue(const asset::MaterialParameterDesc& parameter,
                                const std::vector<std::byte>& parameterData)
{
    const uint32_t valueSize = asset::MaterialTemplateAsset::valueSize(parameter.type);
    if (parameter.byteOffset > parameterData.size() ||
        valueSize > parameterData.size() - parameter.byteOffset)
    {
        ImGui::TextDisabled("Invalid data");
        return;
    }

    ImGui::PushFont(editorFontMono(), 0.0f);
    const std::byte* source = parameterData.data() + parameter.byteOffset;
    switch (parameter.type)
    {
    case asset::MaterialValueType::Float:
    {
        float value = 0.0f;
        std::memcpy(&value, source, sizeof(value));
        ImGui::Text("%.3f", value);
        break;
    }
    case asset::MaterialValueType::Float2:
    case asset::MaterialValueType::Float3:
    case asset::MaterialValueType::Float4:
    {
        const uint32_t count =
            static_cast<uint32_t>(parameter.type) -
            static_cast<uint32_t>(asset::MaterialValueType::Float2) + 2;
        std::array<float, 4> v{};
        std::memcpy(v.data(), source, count * sizeof(float));
        if (count == 2)
        {
            ImGui::Text("%.3f, %.3f", v[0], v[1]);
        }
        else if (count == 3)
        {
            ImGui::Text("%.3f, %.3f, %.3f", v[0], v[1], v[2]);
        }
        else
        {
            ImGui::Text("%.2f, %.2f, %.2f, %.2f", v[0], v[1], v[2], v[3]);
        }
        break;
    }
    case asset::MaterialValueType::Matrix4:
    {
        std::array<float, 16> v{};
        std::memcpy(v.data(), source, sizeof(v));
        for (uint32_t row = 0; row < 4; ++row)
        {
            ImGui::Text("[%.2f, %.2f, %.2f, %.2f]",
                        v[row], v[4 + row], v[8 + row], v[12 + row]);
        }
        break;
    }
    case asset::MaterialValueType::Int:
    {
        int32_t value = 0;
        std::memcpy(&value, source, sizeof(value));
        ImGui::Text("%d", value);
        break;
    }
    case asset::MaterialValueType::UInt:
    {
        uint32_t value = 0;
        std::memcpy(&value, source, sizeof(value));
        ImGui::Text("%u", value);
        break;
    }
    case asset::MaterialValueType::Bool:
    {
        uint32_t value = 0;
        std::memcpy(&value, source, sizeof(value));
        ImGui::TextUnformatted(value != 0 ? "true" : "false");
        break;
    }
    }
    ImGui::PopFont();
}

struct MaterialTextureReimportBatch
{
    std::vector<importer::texture::TextureReimportRequest> requests;
    bool busy = false;
};

[[nodiscard]] MaterialTextureReimportBatch collectTextureReimports(
    const asset::MaterialAsset& material,
    const importer::texture::TextureImportRegistry* textureImports)
{
    MaterialTextureReimportBatch result{};
    if (textureImports == nullptr)
    {
        return result;
    }

    std::vector<asset::TextureAssetHandle> visited;
    for (asset::TextureAssetHandle texture : material.textures())
    {
        if (!texture || std::find(visited.begin(), visited.end(), texture) != visited.end())
        {
            continue;
        }
        visited.push_back(texture);

        const importer::texture::TextureImportRecord* record = textureImports->find(texture);
        if (record == nullptr)
        {
            continue;
        }
        result.busy = result.busy || record->reimporting;
        result.requests.push_back({texture, record->settings});
    }
    return result;
}

} // namespace

MaterialInspectorOutput MaterialInspector::drawMaterialAsset(
    const asset::AssetManager& assets,
    render::ApplicationGuiRenderBridge& texturePreviews,
    const importer::texture::TextureImportRegistry* textureImports,
    asset::MaterialAssetHandle target) const
{
    using namespace widgets;

    MaterialInspectorOutput output{};
    std::optional<InspectorTarget>& navigation = output.navigation;
    if (!assets.contains(target))
    {
        ImGui::TextDisabled("MaterialAsset selection is no longer valid");
        return output;
    }

    const asset::MaterialAsset& material = assets.material(target);
    const char* name = displayName(material.name(), "Unnamed Material");
    static_cast<void>(drawInspectorHeader("MAT", ImVec4(0.84f, 0.42f, 0.46f, 1.0f), name, false));

    const asset::MaterialRenderState& renderState = material.renderState();
    const render::RenderQueue queue = render::renderQueueFor(renderState);

    // Compact state badges directly below header
    if (queue == render::RenderQueue::Transparent)
    {
        editorBadge("TRANSPARENT", ImVec4(0.45f, 0.78f, 0.90f, 1.0f));
    }
    else if (queue == render::RenderQueue::AlphaClip)
    {
        editorBadge("ALPHA CLIP", ImVec4(0.88f, 0.70f, 0.34f, 1.0f));
    }
    else
    {
        editorBadge("OPAQUE", ImVec4(0.48f, 0.78f, 0.56f, 1.0f));
    }
    if (renderState.doubleSided)
    {
        ImGui::SameLine(0.0f, 4.0f);
        editorBadge("2-SIDED", ImVec4(0.72f, 0.64f, 0.88f, 1.0f));
    }

    const MaterialTextureReimportBatch reimportBatch =
        collectTextureReimports(material, textureImports);
    if (!reimportBatch.requests.empty())
    {
        ImGui::SameLine();
        ImGui::BeginDisabled(reimportBatch.busy);
        if (editorButton("Reimport Textures"))
        {
            output.textureReimports = reimportBatch.requests;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip(
                reimportBatch.busy
                    ? "A material texture is already being reimported"
                    : "Cook and replace %zu source-backed textures",
                reimportBatch.requests.size());
        }
    }

    const asset::MaterialTemplateAssetHandle templateHandle = material.materialTemplate();
    const asset::MaterialTemplateAsset* materialTemplate = nullptr;
    if (beginPropertyGrid("##MatHeaderGrid", 0.34f))
    {
        if (templateHandle && assets.contains(templateHandle))
        {
            materialTemplate = &assets.materialTemplate(templateHandle);
            if (drawReference("Template", displayName(materialTemplate->name(), "Unnamed Template"), 0))
            {
                navigation = InspectorTarget{templateHandle};
            }
        }
        else
        {
            drawProperty("Template", "Missing");
        }
        endPropertyGrid();
    }

    if (materialTemplate == nullptr)
    {
        ImGui::TextDisabled("Properties unavailable because the template is missing");
        return output;
    }

    // Properties & Textures (primary editing/inspection data first!)
    if (editorSectionHeader("Parameters & Textures", true))
    {
        constexpr ImGuiTableFlags tableFlags =
            ImGuiTableFlags_BordersInnerV |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_SizingStretchProp |
            ImGuiTableFlags_NoSavedSettings;
        if (ImGui::BeginTable("##MaterialProperties", 3, tableFlags))
        {
            ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.40f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.52f);
            ImGui::TableSetupColumn("##Act", ImGuiTableColumnFlags_WidthFixed, 26.0f);

            for (const asset::MaterialParameterDesc& parameter : materialTemplate->parameters())
            {
                ImGui::PushID(parameter.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextUnformatted(parameter.name.c_str());
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s%s (offset %u)",
                                      materialValueTypeName(parameter.type),
                                      parameter.required ? " [required]" : "",
                                      parameter.byteOffset);
                }
                ImGui::TableSetColumnIndex(1);
                drawMaterialParameterValue(parameter, material.parameterData());
                ImGui::PopID();
            }

            const std::vector<asset::TextureAssetHandle>& textures = material.textures();
            for (const asset::MaterialTextureSlotDesc& slot : materialTemplate->textureSlots())
            {
                ImGui::PushID(slot.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextUnformatted(slot.name.c_str());
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("Slot %u | Image (%u:%u) | Sampler (%u:%u)",
                                      slot.slot,
                                      slot.imageBinding.set, slot.imageBinding.binding,
                                      slot.samplerBinding.set, slot.samplerBinding.binding);
                }

                const asset::TextureAssetHandle textureHandle =
                    slot.slot < textures.size() ? textures[slot.slot] : asset::TextureAssetHandle{};
                ImGui::TableSetColumnIndex(1);
                if (textureHandle && assets.contains(textureHandle))
                {
                    const asset::TextureAsset& texture = assets.texture(textureHandle);
                    constexpr float kThumb = 22.0f;
                    drawTextureImage(texturePreviews, textureHandle, texture, kThumb, kThumb);
                    ImGui::SameLine(0.0f, 5.0f);
                    ImGui::TextUnformatted(displayName(texture.name(), "Unnamed Texture"));
                    ImGui::TableSetColumnIndex(2);
                    if (editorButton(">", ImVec2(-1.0f, 0.0f)))
                    {
                        navigation = InspectorTarget{textureHandle};
                    }
                    if (ImGui::IsItemHovered())
                    {
                        ImGui::SetTooltip("Inspect texture");
                    }
                }
                else
                {
                    ImGui::TextDisabled("None");
                }
                ImGui::PopID();
            }

            ImGui::EndTable();
        }
    }

    // Pipeline State
    if (editorSectionHeader("Pipeline State", true))
    {
        const render::PipelineVariantKey pipelineKey =
            render::makePipelineVariantKey(templateHandle, renderState);
        const std::string queueLabel =
            std::string(renderQueueName(queue)) + " (" +
            std::to_string(render::renderQueueValue(queue)) + ")";

        if (beginPropertyGrid("##MatPipelineGrid", 0.42f))
        {
            drawMonoProperty("Queue", queueLabel.c_str());
            drawMonoProperty("Blend / Cull",
                             (std::string(blendModeName(pipelineKey.blendMode)) + " / " +
                              cullModeName(pipelineKey.cullMode)).c_str());
            drawMonoProperty("Depth Test / Write",
                             (std::string(pipelineKey.depthTestEnabled ? "On" : "Off") + " / " +
                              (pipelineKey.depthWriteEnabled ? "On" : "Off")).c_str());
            drawMonoProperty("Depth Compare", depthCompareName(pipelineKey.depthCompare));
            if (renderState.alphaClipEnabled)
            {
                drawProperty("Alpha Threshold", renderState.alphaClipThreshold);
            }
            endPropertyGrid();
        }
    }

    // Shaders
    if (editorSectionHeader("Shaders", false))
    {
        constexpr ImGuiTableFlags shaderTableFlags =
            ImGuiTableFlags_BordersInnerV |
            ImGuiTableFlags_RowBg |
            ImGuiTableFlags_SizingStretchProp |
            ImGuiTableFlags_NoSavedSettings;
        if (ImGui::BeginTable("##MaterialShaders", 3, shaderTableFlags))
        {
            ImGui::TableSetupColumn("Stage", ImGuiTableColumnFlags_WidthFixed, 34.0f);
            ImGui::TableSetupColumn("Shader", ImGuiTableColumnFlags_WidthStretch, 0.62f);
            ImGui::TableSetupColumn("Entry", ImGuiTableColumnFlags_WidthStretch, 0.38f);

            ImGui::PushFont(editorFontMono(), 0.0f);
            for (asset::ShaderAssetHandle shaderHandle :
                 assets.shaderProgram(materialTemplate->program()).shaders())
            {
                ImGui::PushID(static_cast<int>(shaderHandle.index));
                ImGui::TableNextRow();
                if (shaderHandle && assets.contains(shaderHandle))
                {
                    const asset::ShaderAsset& shader = assets.shader(shaderHandle);
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextDisabled("%s", shaderStageName(shader.stage()));
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(displayName(shader.name(), "Unnamed Shader"));
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(shader.entryPoint().c_str());
                }
                else
                {
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextDisabled("?");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextDisabled("Missing Shader");
                }
                ImGui::PopID();
            }
            ImGui::PopFont();
            ImGui::EndTable();
        }
    }

    return output;
}

std::optional<InspectorTarget> MaterialInspector::drawMaterialTemplate(
    const asset::AssetManager& assets,
    asset::MaterialTemplateAssetHandle target) const
{
    using namespace widgets;

    if (!assets.contains(target))
    {
        ImGui::TextDisabled("MaterialTemplate selection is no longer valid");
        return std::nullopt;
    }

    const asset::MaterialTemplateAsset& materialTemplate = assets.materialTemplate(target);
    const char* name = displayName(materialTemplate.name(), "Unnamed Template");
    static_cast<void>(drawInspectorHeader("TPL", ImVec4(0.74f, 0.64f, 0.88f, 1.0f), name, false));

    if (editorSectionHeader("Layout Summary", true))
    {
        if (beginPropertyGrid("##MatTemplateGrid", 0.42f))
        {
            drawProperty("Name", name);
            drawProperty("Parameters", static_cast<uint32_t>(materialTemplate.parameters().size()));
            drawProperty("Texture Slots", static_cast<uint32_t>(materialTemplate.textureSlots().size()));
            drawProperty("Shaders",
                         static_cast<uint32_t>(
                             assets.shaderProgram(materialTemplate.program()).shaders().size()));
            endPropertyGrid();
        }
    }
    return std::nullopt;
}

} // namespace rubia::editor
