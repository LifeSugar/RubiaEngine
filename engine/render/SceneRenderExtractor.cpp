#include "render/SceneRenderExtractor.hpp"

#include "asset/AssetManager.hpp"
#include "scene/Scene.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace rubia::render
{
namespace
{

template <typename Node, uint32_t InvalidParent>
std::vector<math::Mat4> hierarchyWorldTransforms(
    const std::vector<Node>& nodes,
    const math::Mat4& rootTransform)
{
    std::vector<math::Mat4> world(nodes.size(), math::Mat4(1.0f));
    std::vector<uint8_t> states(nodes.size(), 0);

    std::function<const math::Mat4&(uint32_t)> resolve =
        [&](uint32_t index) -> const math::Mat4&
        {
            if (states[index] == 2)
            {
                return world[index];
            }
            if (states[index] == 1)
            {
                throw std::logic_error(
                    "validated scene/model hierarchy contains a cycle");
            }

            states[index] = 1;
            const uint32_t parent = nodes[index].parent;
            world[index] = parent == InvalidParent
                ? rootTransform * nodes[index].localTransform
                : resolve(parent) * nodes[index].localTransform;
            states[index] = 2;
            return world[index];
        };

    for (uint32_t index = 0;
         index < static_cast<uint32_t>(nodes.size());
         ++index)
    {
        resolve(index);
    }
    return world;
}

} // namespace

std::vector<RenderCandidate> SceneRenderExtractor::extract(
    const scene::Scene& scene,
    const asset::AssetManager& assets) const
{
    std::vector<RenderCandidate> candidates;

    const std::vector<scene::SceneNode>& sceneNodes = scene.nodes();
    const std::vector<math::Mat4> sceneWorld =
        hierarchyWorldTransforms<
            scene::SceneNode,
            scene::kInvalidSceneNodeIndex>(
            sceneNodes,
            math::Mat4(1.0f));

    for (std::size_t sceneIndex = 0;
         sceneIndex < sceneNodes.size();
         ++sceneIndex)
    {
        const scene::SceneNode& sceneNode = sceneNodes[sceneIndex];
        if (!sceneNode.model)
        {
            continue;
        }

        const asset::ModelAsset& model = assets.model(sceneNode.model);
        const std::vector<math::Mat4> modelWorld =
            hierarchyWorldTransforms<
                asset::ModelNode,
                asset::kInvalidModelNodeIndex>(
                model.nodes(),
                sceneWorld[sceneIndex]);

        for (std::size_t modelIndex = 0;
             modelIndex < model.nodes().size();
             ++modelIndex)
        {
            const asset::ModelNode& modelNode = model.nodes()[modelIndex];
            for (asset::MeshAssetHandle meshHandle : modelNode.meshes)
            {
                const asset::MeshAsset& mesh = assets.mesh(meshHandle);
                for (uint32_t submeshIndex = 0;
                     submeshIndex < mesh.submeshes().size();
                     ++submeshIndex)
                {
                    const asset::SubmeshData& submesh =
                        mesh.submeshes()[submeshIndex];
                    RenderCandidate candidate{};
                    candidate.mesh = meshHandle;
                    candidate.submeshIndex = submeshIndex;
                    candidate.material = sceneNode.materialOverride ? sceneNode.materialOverride : submesh.material;
                    candidate.layerMask = sceneNode.layerMask;
                    candidate.boundsCullingMode =
                        sceneNode.boundsCullingMode;
                    candidate.objectData.world = modelWorld[modelIndex];
                    candidate.objectData.normalMatrix = math::transpose(
                        math::inverse(candidate.objectData.world));
                    candidate.worldBounds = math::transformAabb(
                        mesh.localBounds(),
                        candidate.objectData.world);

                    candidates.push_back(candidate);
                }
            }
        }
    }
    return candidates;
}

} // namespace rubia::render
