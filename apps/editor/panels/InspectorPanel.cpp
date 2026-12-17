#include "panels/InspectorPanel.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "content/EditorAssetController.hpp"
#include "inspectors/InspectorWidgets.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"
#include "scene/Scene.hpp"

#include <imgui.h>

#include <iterator>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace rubia::editor
{
namespace
{

template <typename... Visitors>
struct Overloaded : Visitors...
{
    using Visitors::operator()...;
};

template <typename... Visitors>
Overloaded(Visitors...) -> Overloaded<Visitors...>;

} // namespace

std::vector<importer::texture::TextureReimportRequest> InspectorPanel::draw(
    const scene::Scene& scene,
    const asset::AssetManager& assets,
    render::ApplicationGuiRenderBridge& texturePreviews,
    const importer::texture::TextureImportRegistry* textureImports,
    EditorSelection& selection,
    bool* open,
    EditorAssetController* controller)
{
    const bool visible = beginEditorWindow("Inspector", open);
    if (!visible)
    {
        ImGui::End();
        return {};
    }

    if (selection.canNavigateBack())
    {
        if (editorButton("< Back"))
        {
            selection.navigateBack();
        }
        ImGui::Separator();
    }

    std::vector<importer::texture::TextureReimportRequest> textureReimports;
    const std::optional<InspectorTarget> navigation = std::visit(
        Overloaded{
            [](std::monostate) -> std::optional<InspectorTarget>
            {
                ImGui::Spacing();
                ImGui::PushFont(editorFontBold(), 0.0f);
                ImGui::TextDisabled("No Selection");
                ImGui::PopFont();
                ImGui::TextDisabled("Select a node in Scene Hierarchy or an asset in Assets.");
                return std::nullopt;
            },
            [&](SceneNodeTarget target)
            {
                return sceneNodeInspector_.draw(scene, assets, target);
            },
            [&](asset::ModelAssetHandle target)
            {
                return modelInspector_.drawModelAsset(assets, target);
            },
            [&](ModelNodeTarget target)
            {
                return modelInspector_.drawModelNode(scene, assets, target);
            },
            [&](asset::MeshAssetHandle target)
            {
                return modelInspector_.drawMeshAsset(assets, target);
            },
            [&](SubmeshTarget target)
            {
                return modelInspector_.drawSubmesh(assets, target);
            },
            [&](asset::MaterialAssetHandle target)
            {
                MaterialInspectorOutput output = materialInspector_.drawMaterialAsset(
                    assets, texturePreviews, textureImports, target);
                textureReimports.insert(
                    textureReimports.end(),
                    std::make_move_iterator(output.textureReimports.begin()),
                    std::make_move_iterator(output.textureReimports.end()));
                return output.navigation;
            },
            [&](asset::MaterialTemplateAssetHandle target)
            {
                return materialInspector_.drawMaterialTemplate(assets, target);
            },
            [&](asset::TextureAssetHandle target) -> std::optional<InspectorTarget>
            {
                std::optional<importer::texture::TextureReimportRequest> request =
                    textureInspector_.draw(assets, texturePreviews, textureImports, target);
                if (request)
                {
                    textureReimports.push_back(std::move(*request));
                }
                return std::nullopt;
            }},
        selection.target());

    // Compact inline instance editing for SceneNode selection
    if (const auto* target = std::get_if<SceneNodeTarget>(&selection.target());
        controller && target && target->nodeIndex < scene.nodes().size())
    {
        if (editorSectionHeader("Instance Controls", true))
        {
            if (widgets::beginPropertyGrid("##SceneNodeControls", 0.32f))
            {
                math::Vec3 position(scene.nodes()[target->nodeIndex].localTransform[3]);
                if (widgets::drawVec3Control("Position", position, 0.01f, 0.0f))
                {
                    controller->setPosition(target->nodeIndex, position);
                }

                if (widgets::beginPropertyRow("Material", true))
                {
                    const auto material = scene.nodes()[target->nodeIndex].materialOverride;
                    const char* preview = assets.contains(material)
                        ? assets.material(material).name().c_str()
                        : "GLB materials (default)";
                    if (ImGui::BeginCombo("##InstanceMaterial", preview))
                    {
                        if (ImGui::Selectable("GLB materials (default)", !material))
                        {
                            controller->assignMaterial(target->nodeIndex, {});
                        }
                        for (auto handle : assets.materialHandles())
                        {
                            ImGui::PushID(static_cast<int>(handle.index));
                            if (ImGui::Selectable(
                                    assets.material(handle).name().c_str(),
                                    material == handle))
                            {
                                controller->assignMaterial(target->nodeIndex, handle);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndCombo();
                    }
                    widgets::endPropertyRow();
                }

                widgets::endPropertyGrid();
            }
        }
    }

    if (navigation)
    {
        selection.navigateTo(std::move(*navigation));
    }

    ImGui::End();
    return textureReimports;
}

} // namespace rubia::editor
