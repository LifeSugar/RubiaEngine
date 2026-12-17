#include "panels/MaterialAuthoringPanel.hpp"

#include "EditorTheme.hpp"
#include "inspectors/InspectorWidgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <type_traits>

namespace rubia::editor
{
namespace
{

void shaderCombo(const char* label,
                 const asset::AssetManager& assets,
                 asset::ShaderStage stage,
                 asset::ShaderAssetHandle& selected)
{
    if (!assets.contains(selected))
    {
        selected = {};
    }
    const char* preview = selected ? assets.shader(selected).name().c_str() : "Select shader";
    if (widgets::beginPropertyRow(label, true))
    {
        if (ImGui::BeginCombo("##Shader", preview))
        {
            for (auto shader : assets.shaderHandles())
            {
                if (assets.shader(shader).stage() != stage)
                {
                    continue;
                }
                ImGui::PushID(static_cast<int>(shader.index));
                if (ImGui::Selectable(assets.shader(shader).name().c_str(), shader == selected))
                {
                    selected = shader;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        widgets::endPropertyRow();
    }
}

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

void editValue(const char* label, asset::MaterialValue& value)
{
    std::visit(
        [&](auto& data)
        {
            using T = std::decay_t<decltype(data)>;
            if constexpr (std::is_same_v<T, math::Vec3>)
            {
                widgets::drawVec3Control(label, data, 0.01f, 0.0f);
            }
            else if (widgets::beginPropertyRow(label, true))
            {
                ImGui::PushFont(editorFontMono(), 0.0f);
                if constexpr (std::is_same_v<T, float>)
                {
                    ImGui::DragFloat("##Val", &data, 0.01f);
                }
                else if constexpr (std::is_same_v<T, math::Vec2>)
                {
                    ImGui::DragFloat2("##Val", &data.x, 0.01f);
                }
                else if constexpr (std::is_same_v<T, math::Vec4>)
                {
                    ImGui::DragFloat4("##Val", &data.x, 0.01f);
                }
                else if constexpr (std::is_same_v<T, bool>)
                {
                    ImGui::Checkbox("##Val", &data);
                }
                else if constexpr (std::is_same_v<T, int32_t>)
                {
                    ImGui::InputScalar("##Val", ImGuiDataType_S32, &data);
                }
                else if constexpr (std::is_same_v<T, uint32_t>)
                {
                    ImGui::InputScalar("##Val", ImGuiDataType_U32, &data);
                }
                else
                {
                    for (int column = 0; column < 4; ++column)
                    {
                        ImGui::PushID(column);
                        ImGui::SetNextItemWidth(-1.0f);
                        ImGui::DragFloat4("##Column", &data[column].x, 0.01f);
                        ImGui::PopID();
                    }
                }
                ImGui::PopFont();
                widgets::endPropertyRow();
            }
        },
        value);
}

} // namespace

void MaterialAuthoringPanel::draw(const asset::AssetManager& assets,
                                  EditorAssetController& controller)
{
    if (domain_ != assets.domain())
    {
        vertex_ = {};
        fragment_ = {};
        program_ = {};
        template_ = {};
        slots_.clear();
        material_ = {};
        domain_ = assets.domain();
    }

    if (widgets::beginPropertyGrid("##MatAuthorProgram", 0.30f))
    {
        shaderCombo("Vertex Shader", assets, asset::ShaderStage::Vertex, vertex_);
        shaderCombo("Pixel Shader", assets, asset::ShaderStage::Fragment, fragment_);
        widgets::endPropertyGrid();
    }

    ImGui::BeginDisabled(!vertex_ || !fragment_ || controller.busy());
    if (editorButton("Build Program"))
    {
        controller.buildProgram(vertex_, fragment_);
    }
    ImGui::EndDisabled();

    if (program_ != controller.draftProgram())
    {
        program_ = controller.draftProgram();
        template_ = {};
        slots_.clear();
        if (assets.contains(program_))
        {
            const auto& bindings = assets.shaderProgram(program_).interface().bindings;
            for (const auto& binding : bindings)
            {
                if (binding.set != 1 ||
                    binding.type != asset::ShaderResourceType::SampledImage ||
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
                    if (sampler.set == 1 &&
                        sampler.type == asset::ShaderResourceType::Sampler &&
                        std::find(sampler.names.begin(), sampler.names.end(), expected) !=
                            sampler.names.end())
                    {
                        slot.samplerResource = expected;
                    }
                }
                slots_.push_back(std::move(slot));
            }
        }
    }

    if (!assets.contains(program_))
    {
        return;
    }

    if (!slots_.empty() && widgets::beginPropertyGrid("##MatAuthorSlots", 0.30f))
    {
        for (auto& slot : slots_)
        {
            if (widgets::beginPropertyRow(slot.imageResource.c_str(), true))
            {
                const char* preview =
                    slot.samplerResource.empty() ? "Choose sampler" : slot.samplerResource.c_str();
                if (ImGui::BeginCombo("##Sampler", preview))
                {
                    for (const auto& binding : assets.shaderProgram(program_).interface().bindings)
                    {
                        if (binding.set == 1 &&
                            binding.type == asset::ShaderResourceType::Sampler &&
                            !binding.names.empty())
                        {
                            if (ImGui::Selectable(binding.names.front().c_str(),
                                                  binding.names.front() == slot.samplerResource))
                            {
                                slot.samplerResource = binding.names.front();
                            }
                        }
                    }
                    ImGui::EndCombo();
                }
                widgets::endPropertyRow();
            }
        }
        widgets::endPropertyGrid();
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(controller.busy());
    if (editorButton("Generate Material Fields"))
    {
        asset::MaterialTemplateAsset::CreateInfo info;
        info.name = "Editor Material Template";
        info.program = program_;
        info.textureSlots = slots_;
        controller.buildTemplate(std::move(info));
    }
    ImGui::EndDisabled();

    if (template_ != controller.draftTemplate())
    {
        template_ = controller.draftTemplate();
        material_ = {};
        if (assets.contains(template_))
        {
            material_.materialTemplate = template_;
            for (const auto& parameter : assets.materialTemplate(template_).parameters())
            {
                material_.parameters.push_back({parameter.name, initialValue(parameter)});
            }
            for (const auto& slot : assets.materialTemplate(template_).textureSlots())
            {
                material_.textures.push_back({slot.name, {}});
            }
        }
    }

    if (!assets.contains(template_))
    {
        return;
    }

    ImGui::Separator();
    if (widgets::beginPropertyGrid("##MatAuthorFields", 0.30f))
    {
        if (widgets::beginPropertyRow("Name", true))
        {
            ImGui::InputText("##MatName", name_.data(), name_.size());
            widgets::endPropertyRow();
        }
        for (auto& parameter : material_.parameters)
        {
            editValue(parameter.name.c_str(), parameter.value);
        }
        for (auto& slot : material_.textures)
        {
            if (widgets::beginPropertyRow(slot.name.c_str(), true))
            {
                const auto texture = slot.texture;
                const char* preview = assets.contains(texture)
                    ? assets.texture(texture).name().c_str()
                    : "Select texture";
                if (ImGui::BeginCombo("##Tex", preview))
                {
                    for (auto handle : assets.textureHandles())
                    {
                        ImGui::PushID(static_cast<int>(handle.index));
                        if (ImGui::Selectable(assets.texture(handle).name().c_str(),
                                              handle == texture))
                        {
                            slot.texture = handle;
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::BeginDragDropTarget())
                {
                    if (const auto* payload = ImGui::AcceptDragDropPayload(TexturePayload))
                    {
                        if (payload->DataSize == sizeof(asset::TextureAssetHandle))
                        {
                            std::memcpy(&slot.texture, payload->Data, sizeof(slot.texture));
                        }
                    }
                    ImGui::EndDragDropTarget();
                }
                widgets::endPropertyRow();
            }
        }
        if (widgets::beginPropertyRow("Double Sided", true))
        {
            ImGui::Checkbox("##DoubleSided", &material_.renderState.doubleSided);
            widgets::endPropertyRow();
        }
        if (widgets::beginPropertyRow("Alpha Clip", true))
        {
            ImGui::Checkbox("##AlphaClip", &material_.renderState.alphaClipEnabled);
            widgets::endPropertyRow();
        }
        if (material_.renderState.alphaClipEnabled && widgets::beginPropertyRow("Alpha Threshold", true))
        {
            ImGui::PushFont(editorFontMono(), 0.0f);
            ImGui::SliderFloat("##Threshold", &material_.renderState.alphaClipThreshold, 0.0f, 1.0f);
            ImGui::PopFont();
            widgets::endPropertyRow();
        }
        widgets::endPropertyGrid();
    }

    bool missing = false;
    for (const auto& texture : material_.textures)
    {
        missing |= !assets.contains(texture.texture);
    }

    ImGui::BeginDisabled(controller.busy() || missing || name_[0] == '\0');
    if (editorButton("Create Material Asset", ImVec2(0.0f, 0.0f), true))
    {
        material_.name = name_.data();
        controller.createMaterial(material_);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("Drag onto a scene instance to apply.");
}

} // namespace rubia::editor
