#include "inspectors/ModelInspector.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "inspectors/InspectorWidgets.hpp"
#include "scene/Scene.hpp"

#include <imgui.h>

#include <vector>

namespace rubia::editor
{
namespace
{

[[nodiscard]] math::Mat4 sceneNodeWorldTransform(const scene::Scene& scene, uint32_t nodeIndex)
{
    const std::vector<scene::SceneNode>& nodes = scene.nodes();
    std::vector<uint32_t> ancestors;
    uint32_t current = nodeIndex;
    while (current != scene::kInvalidSceneNodeIndex)
    {
        ancestors.push_back(current);
        current = nodes[current].parent;
    }

    math::Mat4 world(1.0f);
    for (auto iterator = ancestors.rbegin(); iterator != ancestors.rend(); ++iterator)
    {
        world *= nodes[*iterator].localTransform;
    }
    return world;
}

} // namespace

std::optional<InspectorTarget> ModelInspector::drawModelAsset(
    const asset::AssetManager& assets,
    asset::ModelAssetHandle target) const
{
    using namespace widgets;

    if (!assets.contains(target))
    {
        ImGui::TextDisabled("ModelAsset selection is no longer valid");
        return std::nullopt;
    }

    const asset::ModelAsset& model = assets.model(target);
    const char* name = displayName(model.name(), "Unnamed Model");
    static_cast<void>(drawInspectorHeader("MODEL", ImVec4(0.56f, 0.74f, 0.94f, 1.0f), name, false));

    if (editorSectionHeader("Summary", true))
    {
        if (beginPropertyGrid("##ModelSummary", 0.36f))
        {
            drawProperty("Name", name);
            drawProperty("Nodes", static_cast<uint32_t>(model.nodes().size()));
            endPropertyGrid();
        }
    }

    if (editorSectionHeader("Model Nodes", true))
    {
        for (uint32_t index = 0; index < static_cast<uint32_t>(model.nodes().size()); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            const asset::ModelNode& node = model.nodes()[index];
            editorIconInline(EditorIcon::Node);
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::Selectable(displayName(node.name, "Unnamed ModelNode")))
            {
                ImGui::PopID();
                return InspectorTarget{ModelNodeTarget{target, index, std::nullopt}};
            }
            ImGui::PopID();
        }
    }

    return std::nullopt;
}

std::optional<InspectorTarget> ModelInspector::drawModelNode(
    const scene::Scene& scene,
    const asset::AssetManager& assets,
    ModelNodeTarget target)
{
    using namespace widgets;

    if (!assets.contains(target.model) ||
        target.nodeIndex >= assets.model(target.model).nodes().size())
    {
        ImGui::TextDisabled("ModelNode selection is no longer valid");
        return std::nullopt;
    }

    const asset::ModelAsset& model = assets.model(target.model);
    const asset::ModelNode& node = model.nodes()[target.nodeIndex];
    if (target.sceneNodeIndex &&
        (*target.sceneNodeIndex >= scene.nodes().size() ||
         scene.nodes()[*target.sceneNodeIndex].model != target.model))
    {
        ImGui::TextDisabled("ModelNode scene instance is no longer valid");
        return std::nullopt;
    }

    const char* name = displayName(node.name, "Unnamed ModelNode");
    static_cast<void>(drawInspectorHeader("M-NODE", ImVec4(0.56f, 0.74f, 0.94f, 1.0f), name, false));

    if (editorSectionHeader("Summary", true))
    {
        if (beginPropertyGrid("##ModelNodeSummary", 0.38f))
        {
            drawProperty("Name", name);
            drawProperty("Node Index", target.nodeIndex);
            drawProperty("Parent", node.parent == asset::kInvalidModelNodeIndex ? "Model Root" : "ModelNode");
            drawProperty("Mesh Refs", static_cast<uint32_t>(node.meshes.size()));
            endPropertyGrid();
        }
    }

    math::Mat4 inspectedTransform = node.localTransform;
    TransformPanel::Space transformSpace = TransformPanel::Space::LocalToParent;
    if (node.parent == asset::kInvalidModelNodeIndex)
    {
        transformSpace = TransformPanel::Space::World;
        if (target.sceneNodeIndex)
        {
            inspectedTransform =
                sceneNodeWorldTransform(scene, *target.sceneNodeIndex) * node.localTransform;
        }
    }
    transformPanel_.draw(inspectedTransform, transformSpace);
    return std::nullopt;
}

std::optional<InspectorTarget> ModelInspector::drawMeshAsset(
    const asset::AssetManager& assets,
    asset::MeshAssetHandle target) const
{
    using namespace widgets;

    if (!assets.contains(target))
    {
        ImGui::TextDisabled("MeshAsset selection is no longer valid");
        return std::nullopt;
    }

    const asset::MeshAsset& mesh = assets.mesh(target);
    const char* name = displayName(mesh.name(), "Unnamed Mesh");
    static_cast<void>(drawInspectorHeader("MESH", ImVec4(0.52f, 0.76f, 0.88f, 1.0f), name, false));

    if (editorSectionHeader("Geometry", true))
    {
        if (beginPropertyGrid("##MeshSummary", 0.38f))
        {
            drawProperty("Name", name);
            drawProperty("Vertices", static_cast<uint32_t>(mesh.vertices().size()));
            drawProperty("Indices", static_cast<uint32_t>(mesh.indices().size()));
            drawProperty("Submeshes", static_cast<uint32_t>(mesh.submeshes().size()));
            endPropertyGrid();
        }
    }
    return std::nullopt;
}

std::optional<InspectorTarget> ModelInspector::drawSubmesh(
    const asset::AssetManager& assets,
    SubmeshTarget target) const
{
    using namespace widgets;

    if (!assets.contains(target.mesh) ||
        target.submeshIndex >= assets.mesh(target.mesh).submeshes().size())
    {
        ImGui::TextDisabled("Submesh selection is no longer valid");
        return std::nullopt;
    }

    const asset::SubmeshData& submesh =
        assets.mesh(target.mesh).submeshes()[target.submeshIndex];
    const std::string title = "Submesh " + std::to_string(target.submeshIndex);
    static_cast<void>(drawInspectorHeader("SUBMESH", ImVec4(0.52f, 0.76f, 0.88f, 1.0f), title.c_str(), false));

    std::optional<InspectorTarget> navigation;
    if (editorSectionHeader("Range & Material", true))
    {
        if (beginPropertyGrid("##SubmeshSummary", 0.38f))
        {
            drawProperty("Submesh Index", target.submeshIndex);
            drawProperty("Vertices", submesh.vertexCount);
            drawProperty("Indices", submesh.indexCount);

            if (submesh.material && assets.contains(submesh.material))
            {
                const asset::MaterialAsset& material = assets.material(submesh.material);
                if (drawReference("Material", displayName(material.name(), "Unnamed Material"), 0))
                {
                    navigation = InspectorTarget{submesh.material};
                }
            }
            else
            {
                drawProperty("Material", "None");
            }
            endPropertyGrid();
        }
    }

    return navigation;
}

} // namespace rubia::editor
