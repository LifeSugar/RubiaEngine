#pragma once

#include "asset/AssetFwd.hpp"
#include "render/ResourcePreparation.hpp"
#include "rubia/ShaderArtifact.hpp"

namespace rubia::scene
{
class Scene;
}

namespace rubia::editor
{

struct EditorImports;

/// Borrowed for one command update. The host advances the preparation session
/// and stops the controller before destroying it or replacing the asset store.
struct EditorContext
{
    asset::AssetManager& assets;
    scene::Scene& scene;
    render::ResourcePreparation* preparations = nullptr;
    asset::MaterialAssetHandle defaultModelMaterial;
    ShaderTarget shaderTarget;
    // Explicit opt-in for headless tools and the wireframe viewport. A missing
    // preparation session alone must never publish incomplete GPU resources.
    bool cpuOnly = false;
    EditorImports* imports = nullptr;
};

} // namespace rubia::editor
