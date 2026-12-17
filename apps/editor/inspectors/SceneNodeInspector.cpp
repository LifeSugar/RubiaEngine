#include "inspectors/SceneNodeInspector.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "inspectors/InspectorWidgets.hpp"
#include "scene/Scene.hpp"

#include <imgui.h>

namespace rubia::editor
{

std::optional<InspectorTarget> SceneNodeInspector::draw(
    const scene::Scene& scene,
    const asset::AssetManager& assets,
    SceneNodeTarget target) const
{
    using namespace widgets;

    if (target.nodeIndex >= scene.nodes().size())
    {
        ImGui::TextDisabled("SceneNode selection is no longer valid");
        return std::nullopt;
    }

    const scene::SceneNode& node = scene.nodes()[target.nodeIndex];
    const char* name = displayName(node.name, "Unnamed SceneNode");
    static_cast<void>(drawInspectorHeader("NODE", ImVec4(0.45f, 0.72f, 0.94f, 1.0f), name, false));

    std::optional<InspectorTarget> navigation;
    if (editorSectionHeader("Overview", true))
    {
        if (beginPropertyGrid("##SceneNodeOverview", 0.34f))
        {
            drawProperty("Name", name);
            drawProperty("Node Index", target.nodeIndex);
            drawProperty("Parent", node.parent == scene::kInvalidSceneNodeIndex ? "Scene Root" : "SceneNode");

            if (node.model && assets.contains(node.model))
            {
                const asset::ModelAsset& model = assets.model(node.model);
                if (drawReference("Model", displayName(model.name(), "Unnamed Model"), 0))
                {
                    navigation = InspectorTarget{node.model};
                }
            }
            else
            {
                drawProperty("Model", "None");
            }
            endPropertyGrid();
        }
    }

    return navigation;
}

} // namespace rubia::editor
