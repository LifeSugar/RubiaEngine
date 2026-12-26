#include "panels/SceneHierarchyPanel.hpp"
#include "panels/DragPayloads.hpp"

#include "EditorSelection.hpp"
#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "asset/ModelAsset.hpp"
#include "content/EditorAssetController.hpp"
#include "scene/Scene.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace rubia::editor
{
namespace
{

void drawSelectedAccentBar(bool selected)
{
    if (!selected || !ImGui::IsItemVisible())
    {
        return;
    }
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(min.x, min.y + 1.0f),
        ImVec2(min.x + 2.0f, max.y - 1.0f),
        ImGui::GetColorU32(ImGuiCol_CheckMark));
}

bool drawIconTreeNode(const char* id,
                      const char* label,
                      ImGuiTreeNodeFlags flags,
                      EditorIcon icon,
                      ImU32 iconColor)
{
    const float iconExtent = ImGui::GetTextLineHeight() * 0.70f;
    // Leave clean left padding inside the tree label for our crisp vector icon.
    std::string paddedLabel = "     ";
    paddedLabel += label;

    const bool open = ImGui::TreeNodeEx(id, flags, "%s", paddedLabel.c_str());
    drawSelectedAccentBar((flags & ImGuiTreeNodeFlags_Selected) != 0);

    if (ImGui::IsItemVisible())
    {
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const float arrowOffset = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.x * 2.0f;
        const ImVec2 center(min.x + arrowOffset + iconExtent * 0.42f, (min.y + max.y) * 0.5f);
        drawEditorIcon(ImGui::GetWindowDrawList(), center, iconExtent, icon, iconColor);
    }
    return open;
}

void acceptAssetDrop(EditorAssetController* controller,
                     uint32_t node = scene::kInvalidSceneNodeIndex)
{
    if (!controller || !ImGui::BeginDragDropTarget())
    {
        return;
    }
    if (const auto* payload = ImGui::AcceptDragDropPayload(ModelPayload))
    {
        if (payload->DataSize == sizeof(asset::ModelAssetHandle))
        {
            asset::ModelAssetHandle handle;
            std::memcpy(&handle, payload->Data, sizeof(handle));
            controller->instantiate(handle, node);
        }
    }
    if (const auto* payload = ImGui::AcceptDragDropPayload(ModelFilePayload))
    {
        if (payload->DataSize > 1 &&
            static_cast<const char*>(payload->Data)[payload->DataSize - 1] == '\0')
        {
            controller->importFile(
                std::filesystem::u8path(static_cast<const char*>(payload->Data)),
                {},
                true,
                node);
        }
    }
    if (node != scene::kInvalidSceneNodeIndex)
    {
        if (const auto* payload = ImGui::AcceptDragDropPayload(MaterialPayload))
        {
            if (payload->DataSize == sizeof(asset::MaterialAssetHandle))
            {
                asset::MaterialAssetHandle handle;
                std::memcpy(&handle, payload->Data, sizeof(handle));
                controller->assignMaterial(node, handle);
            }
        }
    }
    ImGui::EndDragDropTarget();
}

struct ModelHierarchy final
{
    std::vector<uint32_t> roots;
    std::vector<std::vector<uint32_t>> children;
};

[[nodiscard]] ModelHierarchy buildModelHierarchy(const asset::ModelAsset& model)
{
    const std::vector<asset::ModelNode>& nodes = model.nodes();
    ModelHierarchy hierarchy{};
    hierarchy.children.resize(nodes.size());
    hierarchy.roots.reserve(nodes.size());

    for (uint32_t index = 0; index < static_cast<uint32_t>(nodes.size()); ++index)
    {
        const uint32_t parent = nodes[index].parent;
        if (parent == asset::kInvalidModelNodeIndex)
        {
            hierarchy.roots.push_back(index);
        }
        else if (parent < nodes.size())
        {
            hierarchy.children[parent].push_back(index);
        }
    }
    return hierarchy;
}

void drawMeshHierarchy(const asset::AssetManager& assets,
                       asset::MeshAssetHandle meshHandle,
                       EditorSelection& selection)
{
    if (!assets.contains(meshHandle))
    {
        ImGui::TextDisabled("Missing MeshAsset");
        return;
    }

    const asset::MeshAsset& mesh = assets.mesh(meshHandle);
    const bool hasSubmeshes = !mesh.submeshes().empty();
    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow |
        ImGuiTreeNodeFlags_SpanAvailWidth |
        ImGuiTreeNodeFlags_FramePadding;

    const asset::MeshAssetHandle* selectedMesh =
        std::get_if<asset::MeshAssetHandle>(&selection.target());
    if (selectedMesh != nullptr && *selectedMesh == meshHandle)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (!hasSubmeshes)
    {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }

    const char* meshLabel = mesh.name().empty() ? "Unnamed Mesh" : mesh.name().c_str();
    const bool meshOpen = drawIconTreeNode(
        meshLabel, meshLabel, flags, EditorIcon::Mesh, IM_COL32(138, 178, 220, 210));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
    {
        selection.select(meshHandle);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("MeshAsset (read-only)");
    }

    if (meshOpen && hasSubmeshes)
    {
        for (uint32_t submeshIndex = 0;
             submeshIndex < static_cast<uint32_t>(mesh.submeshes().size());
             ++submeshIndex)
        {
            ImGui::PushID(static_cast<int>(submeshIndex));
            ImGuiTreeNodeFlags submeshFlags =
                ImGuiTreeNodeFlags_Leaf |
                ImGuiTreeNodeFlags_NoTreePushOnOpen |
                ImGuiTreeNodeFlags_SpanAvailWidth |
                ImGuiTreeNodeFlags_FramePadding;

            const SubmeshTarget* selectedSubmesh =
                std::get_if<SubmeshTarget>(&selection.target());
            if (selectedSubmesh != nullptr &&
                selectedSubmesh->mesh == meshHandle &&
                selectedSubmesh->submeshIndex == submeshIndex)
            {
                submeshFlags |= ImGuiTreeNodeFlags_Selected;
            }

            const std::string label = "Submesh " + std::to_string(submeshIndex);
            drawIconTreeNode(
                label.c_str(), label.c_str(), submeshFlags, EditorIcon::Submesh,
                IM_COL32(138, 178, 220, 165));
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            {
                selection.select(SubmeshTarget{meshHandle, submeshIndex});
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Submesh (read-only)");
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
}

void drawModelHierarchy(const asset::AssetManager& assets,
                        const asset::ModelAsset& model,
                        asset::ModelAssetHandle modelHandle,
                        uint32_t sceneNodeIndex,
                        EditorSelection& selection)
{
    const std::vector<asset::ModelNode>& nodes = model.nodes();
    if (nodes.empty())
    {
        return;
    }

    const ModelHierarchy hierarchy = buildModelHierarchy(model);
    ImGui::PushID("ModelAssetHierarchy");
    ImGui::PushID(static_cast<int>(sceneNodeIndex));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));

    std::function<void(uint32_t)> drawModelNode = [&](uint32_t nodeIndex)
    {
        const asset::ModelNode& node = nodes[nodeIndex];
        const bool hasChildren =
            !hierarchy.children[nodeIndex].empty() || !node.meshes.empty();

        ImGuiTreeNodeFlags flags =
            ImGuiTreeNodeFlags_OpenOnArrow |
            ImGuiTreeNodeFlags_SpanAvailWidth |
            ImGuiTreeNodeFlags_FramePadding;

        const ModelNodeTarget* selected =
            std::get_if<ModelNodeTarget>(&selection.target());
        if (selected != nullptr &&
            selected->model == modelHandle &&
            selected->nodeIndex == nodeIndex &&
            selected->sceneNodeIndex == sceneNodeIndex)
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }
        if (!hasChildren)
        {
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        }

        ImGui::PushID(static_cast<int>(nodeIndex));
        const char* label = node.name.empty() ? "Unnamed ModelNode" : node.name.c_str();
        const bool nodeOpen = drawIconTreeNode(
            label, label, flags, EditorIcon::Model, IM_COL32(150, 158, 172, 190));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            selection.select(ModelNodeTarget{modelHandle, nodeIndex, sceneNodeIndex});
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("ModelNode (read-only)");
        }

        if (nodeOpen && hasChildren)
        {
            for (uint32_t childIndex : hierarchy.children[nodeIndex])
            {
                drawModelNode(childIndex);
            }
            ImGui::PushID("MeshReferences");
            for (std::size_t meshIndex = 0; meshIndex < node.meshes.size(); ++meshIndex)
            {
                ImGui::PushID(static_cast<int>(meshIndex));
                drawMeshHierarchy(assets, node.meshes[meshIndex], selection);
                ImGui::PopID();
            }
            ImGui::PopID();
            ImGui::TreePop();
        }
        ImGui::PopID();
    };

    for (uint32_t rootIndex : hierarchy.roots)
    {
        drawModelNode(rootIndex);
    }

    ImGui::PopStyleColor();
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace

void SceneHierarchyPanel::draw(const scene::Scene& scene,
                               const asset::AssetManager& assets,
                               EditorSelection& selection,
                               bool* open,
                               EditorAssetController* controller)
{
    const bool visible = beginEditorWindow("Scene Hierarchy", open);
    if (!visible)
    {
        ImGui::End();
        return;
    }

    const std::vector<scene::SceneNode>& nodes = scene.nodes();

    // Compact single-line search + object count header
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    char countText[24];
    std::snprintf(countText, sizeof(countText), "%zu", nodes.size());
    ImGui::PushFont(editorFontMono(), 0.0f);
    const float countWidth = ImGui::CalcTextSize(countText).x + 14.0f * scale;
    ImGui::PopFont();

    ImGui::SetNextItemWidth(std::max(40.0f, ImGui::GetContentRegionAvail().x - countWidth - 5.0f * scale));
    ImGui::InputTextWithHint("##HierarchyFilter", "Filter...", filter_.data(), filter_.size());
    const ImGuiTextFilter filter(filter_.data());

    ImGui::SameLine(0.0f, 5.0f * scale);
    editorBadge(countText, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Separator();

    // Validate selection against current scene/assets
    if (const SceneNodeTarget* target = std::get_if<SceneNodeTarget>(&selection.target());
        target != nullptr && target->nodeIndex >= nodes.size())
    {
        selection.clear();
    }
    else if (const ModelNodeTarget* target = std::get_if<ModelNodeTarget>(&selection.target());
             target != nullptr &&
             (!assets.contains(target->model) ||
              target->nodeIndex >= assets.model(target->model).nodes().size() ||
              (target->sceneNodeIndex && *target->sceneNodeIndex >= nodes.size())))
    {
        selection.clear();
    }
    else if (const asset::MeshAssetHandle* target =
                 std::get_if<asset::MeshAssetHandle>(&selection.target());
             target != nullptr && !assets.contains(*target))
    {
        selection.clear();
    }
    else if (const SubmeshTarget* target = std::get_if<SubmeshTarget>(&selection.target());
             target != nullptr &&
             (!assets.contains(target->mesh) ||
              target->submeshIndex >= assets.mesh(target->mesh).submeshes().size()))
    {
        selection.clear();
    }

    std::vector<uint32_t> roots;
    std::vector<std::vector<uint32_t>> children(nodes.size());
    roots.reserve(nodes.size());
    for (uint32_t index = 0; index < static_cast<uint32_t>(nodes.size()); ++index)
    {
        const uint32_t parent = nodes[index].parent;
        if (parent == scene::kInvalidSceneNodeIndex)
        {
            roots.push_back(index);
        }
        else
        {
            children[parent].push_back(index);
        }
    }

    std::function<bool(uint32_t)> matchesFilter = [&](uint32_t nodeIndex) -> bool
    {
        if (!filter.IsActive())
        {
            return true;
        }
        const char* name = nodes[nodeIndex].name.empty()
            ? "Unnamed SceneNode"
            : nodes[nodeIndex].name.c_str();
        if (filter.PassFilter(name))
        {
            return true;
        }
        for (uint32_t child : children[nodeIndex])
        {
            if (matchesFilter(child))
            {
                return true;
            }
        }
        return false;
    };

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 1.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 1.0f));

    const std::string sceneLabel = scene.name().empty() ? "Untitled Scene" : scene.name();
    const ImGuiTreeNodeFlags sceneFlags =
        ImGuiTreeNodeFlags_DefaultOpen |
        ImGuiTreeNodeFlags_OpenOnArrow |
        ImGuiTreeNodeFlags_SpanAvailWidth |
        ImGuiTreeNodeFlags_FramePadding;

    ImGui::PushFont(editorFontBold(), 0.0f);
    const bool sceneOpen = drawIconTreeNode(
        "##SceneRoot",
        sceneLabel.c_str(),
        sceneFlags,
        EditorIcon::Scene,
        ImGui::GetColorU32(ImGuiCol_CheckMark));
    ImGui::PopFont();

    acceptAssetDrop(controller);

    if (sceneOpen)
    {
        if (nodes.empty())
        {
            ImGui::TextDisabled("Empty scene — drag a GLB/Model here");
        }

        std::function<void(uint32_t)> drawNode = [&](uint32_t nodeIndex)
        {
            if (!matchesFilter(nodeIndex))
            {
                return;
            }

            const scene::SceneNode& node = nodes[nodeIndex];
            const asset::ModelAsset* model = nullptr;
            if (node.model && assets.contains(node.model))
            {
                model = &assets.model(node.model);
            }

            const bool hasModelHierarchy = model != nullptr && !model->nodes().empty();
            const bool hasChildren = !children[nodeIndex].empty() || hasModelHierarchy;

            ImGuiTreeNodeFlags flags =
                ImGuiTreeNodeFlags_OpenOnArrow |
                ImGuiTreeNodeFlags_SpanAvailWidth |
                ImGuiTreeNodeFlags_FramePadding;

            const SceneNodeTarget* selected = std::get_if<SceneNodeTarget>(&selection.target());
            if (selected != nullptr && selected->nodeIndex == nodeIndex)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }
            if (!hasChildren)
            {
                flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
            }
            else if (hasModelHierarchy && !filter.IsActive())
            {
                flags |= ImGuiTreeNodeFlags_DefaultOpen;
            }

            ImGui::PushID(static_cast<int>(nodeIndex));
            const char* label = node.name.empty() ? "Unnamed SceneNode" : node.name.c_str();
            const ImU32 iconColor = node.materialOverride
                ? IM_COL32(226, 174, 96, 230)
                : IM_COL32(198, 206, 218, 210);
            const bool nodeOpen = drawIconTreeNode(
                label,
                label,
                flags,
                model ? EditorIcon::Model : EditorIcon::Node,
                iconColor);
            acceptAssetDrop(controller, nodeIndex);

            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            {
                selection.select(SceneNodeTarget{nodeIndex});
            }

            if (nodeOpen && hasChildren)
            {
                for (uint32_t childIndex : children[nodeIndex])
                {
                    drawNode(childIndex);
                }
                if (model != nullptr)
                {
                    drawModelHierarchy(assets, *model, node.model, nodeIndex, selection);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        };

        for (uint32_t rootIndex : roots)
        {
            drawNode(rootIndex);
        }
        ImGui::TreePop();
    }

    ImGui::PopStyleVar(2);

    ImGui::InvisibleButton(
        "##DropModelHere",
        ImVec2(-1.0f, std::max(32.0f, ImGui::GetContentRegionAvail().y)));
    acceptAssetDrop(controller);

    if (ImGui::IsWindowHovered() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsAnyItemHovered())
    {
        selection.clear();
    }

    ImGui::End();
}

} // namespace rubia::editor
