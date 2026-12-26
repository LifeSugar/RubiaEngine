#include "EditorContext.hpp"
#include "OrbitCamera.hpp"
#include "content/EditorAssetController.hpp"

#if defined(IMGUI_VERSION) || defined(QT_VERSION) || defined(VK_VERSION_1_0) ||                    \
    defined(GLFW_VERSION_MAJOR)
#error "EditorCore leaked a GUI or native graphics dependency"
#endif

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace rubia;
namespace
{
void require(bool ok, const char* error)
{
    if (!ok)
        throw std::runtime_error(error);
}
} // namespace

int main()
{
    try
    {
        asset::AssetManager assets;
        scene::Scene scene({"Test", {}});
        editor::EditorSelection selection;
        editor::EditorContext context{assets, scene};
        editor::EditorAssetController controller;
        // A command submitted before the first tick belongs to the initial domain.
        controller.browse(std::filesystem::u8path(PROJECT_SOURCE_DIR) / "Assets/Models");
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (controller.browsing() && std::chrono::steady_clock::now() < deadline)
        {
            controller.update(context, selection);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(controller.directoryRevision() == 1 && !controller.files().empty(),
                "headless asset browsing requires neither GUI nor preparation");
        selection.select(editor::SceneNodeTarget{2});
        selection.navigateTo(editor::SceneNodeTarget{3});
        require(selection.canNavigateBack(), "navigation history");
        selection.navigateBack();
        require(std::get<editor::SceneNodeTarget>(selection.target()).nodeIndex == 2,
                "back navigation");

        editor::OrbitCamera orbit;
        orbit.setAspect(0.6f);
        orbit.frame({{-1, -1, -1}, {1, 1, 1}});
        orbit.orbit(330, 50);
        for (float x : {-1.0f, 1.0f})
            for (float y : {-1.0f, 1.0f})
                for (float z : {-1.0f, 1.0f})
                {
                    auto p = orbit.camera().getViewProjectionMatrix() * math::Vec4(x, y, z, 1);
                    require(std::abs(p.x) < p.w && std::abs(p.y) < p.w && p.z > 0 && p.z < p.w,
                            "portrait camera cut off the framed bounds");
                }
        asset::MeshAsset::CreateInfo mesh;
        mesh.name = "Triangle";
        mesh.vertices = {{{-1, -1, 0}}, {{1, -1, 0}}, {{0, 1, 0}}};
        mesh.submeshes.push_back({0, 3, 0, 0, {}});
        asset::ModelNode child;
        child.name = "child";
        child.meshes = {assets.createMesh(std::move(mesh))};
        auto model = assets.createModel({"Triangle", {std::move(child)}});
        const auto parent = scene.addNode({"Parent", math::translationMatrix({3, 0, 0})});
        const auto index =
            scene.addNode({"Child", math::translationMatrix({-3, 0, 0}), parent, model});
        require(orbit.pick(scene, assets, 0, 0) == index,
                "child picking ignored parent transformation");
        const auto box = orbit.projectedBounds(scene, assets, index);
        require(box && box->x < 0 && box->y < 0 && box->z > 0 && box->w > 0,
                "selection box ignored parent transformation");
        orbit.setAngles(0, -90);
        require(orbit.ray(0, 0).y < -0.999f && orbit.projectedBounds(scene, assets, index),
                "top angle lost the orbit target");
        scene.setLayerMask(index, render::LayerMask::none());
        require(!orbit.pick(scene, assets, 0, 0), "hidden instance was picked");
        require(!orbit.projectedBounds(scene, assets, index),
                "hidden instance left a selection box");
        orbit.zoom(1e5f);
        orbit.orbit(1, 1000);
        orbit.pan(0.2f, -0.2f);
        require(orbit.distance() > 0 && std::isfinite(orbit.camera().getPosition().y),
                "degenerate camera after extreme input");
        controller.instantiate(model);
        controller.update(context, selection);
        require(controller.busy() && scene.nodes().size() == 2, "unbound GPU job published early");
        assets = asset::AssetManager{};
        controller.update(context, selection);
        require(!controller.busy(), "stale command survived asset domain replacement");
        std::cout << "EditorCore passed without GUI or GPU\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
