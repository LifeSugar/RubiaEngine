#pragma once

#include "asset/AssetManager.hpp"
#include "render/Camera.hpp"
#include "content/DemoContent.hpp"
#include "DebugOverlay.hpp"
#include "texture/TextureImportRegistry.hpp"
#include "resources/RenderAssetStore.hpp"
#include "scene/Scene.hpp"
#include "backend/ApplicationBackend.hpp"
#include "resources/ResourcePreparationSession.hpp"
#include "glfw/Window.hpp"

#include <cstdint>
#include <atomic>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <stdexcept>

namespace rubia::test
{
class AppSmokeTests;
class AppBackendTests;
}

namespace rubia::runtime
{

class App
{
public:
    struct RunConfig
    {
        uint32_t windowWidth = 1280;
        uint32_t windowHeight = 720;
        std::string windowTitle = "RubiaEngine";
        bool debugOverlay = false;
        render::ResourcePreparationOptions resourcePreparation;
        GraphicsApi graphicsApi = GraphicsApi::Vulkan;
        render::OutputMode outputMode = render::OutputMode::Runtime;
        editor::DemoContentLoader::CreateInfo demoContent{
            "ABeautifulGame_extracted/ABeautifulGame.gltf",
            "shaders/triangle.vert.hlsl",
            "shaders/triangle.frag.hlsl",
            "shaders/present.vert.hlsl",
            "shaders/present.frag.hlsl",
            "assets",
            editor::DemoContentLoader::TextureImportPolicy{
                importer::texture::KtxPayloadEncoding::Uastc,
                true,
                asset::TextureFormat::BC7UNorm,
                asset::TextureFormat::BC7UNorm,
                asset::TextureFormat::BC5UNorm,
                true}};
    };

    ~App();

    void setPreferIntegratedGPU(bool enabled);

    static bool supportsDebugOverlay() noexcept;
    void run(const RunConfig& config);
    // Frontend callers submit CPU handles/snapshots without a Vulkan cache or device.
    [[nodiscard]] render::ResourcePreparation& resourcePreparation()
    {
        if (!resourcePreparation_) throw std::logic_error("application backend is not initialized");
        return *resourcePreparation_;
    }
private:
    struct PreparedContent
    {
        asset::AssetManager assets;
        scene::Scene scene;
        importer::texture::TextureImportRegistry textureImports;
        editor::DemoContent content;
    };

#ifdef NDEBUG
    static constexpr bool kEnableValidationLayers = false;
#else
    static constexpr bool kEnableValidationLayers = true;
#endif

    platform::glfw::Window window;
    // Device outlives asset owners, preparation, the optional overlay.
    std::unique_ptr<ApplicationBackend> backend_;
    asset::AssetManager assetManager;
    importer::texture::TextureImportRegistry textureImports;
    editor::DemoContent demoContent;
    scene::Scene scene;
    render::RenderAssetStore renderAssets;
    std::unique_ptr<render::ResourcePreparationSession> resourcePreparation_;
    // Must be destroyed before the renderer, device, and GLFW window.
    std::unique_ptr<DebugOverlay> overlay_;

    render::Camera camera;
    static constexpr uint32_t kMaxFramesInFlight = 2;
    ContentLoadStatus contentLoadStatus_;
    editor::DemoContentLoader::CreateInfo contentLoadConfig_;
    std::shared_ptr<std::atomic<bool>> contentLoadCancelled_;
    std::future<std::unique_ptr<PreparedContent>> contentLoadFuture_;
    std::shared_ptr<PreparedContent> preparedContent_;
    bool preferIntegratedGpu = false;
    bool presentationReconfigureRequested_ = false;
    double lastFramebufferResizeTime = 0.0;
    static constexpr double kPresentationResizeDebounceSeconds = 0.15;

private:
    void initWindow(const RunConfig& config, bool visible = true);
    void initBackend(const RunConfig& config);
    void startEmptyScene(const RunConfig& config);
    void startContentLoading();
    void updateContentLoading();
    void discardContentLoading() noexcept;
    void mainLoop();
    void cleanup();
    const render::GuiOverlay* drawOverlay(std::size_t draws = 0);
    void setupCamera();

    void reconfigurePresentation();
    void requestPresentationReconfigure();
    bool isPresentationReconfigureDue() const;

    [[nodiscard]] render::RenderFrame makeRenderFrame();

    friend class PreparationGallery;
    friend class rubia::test::AppSmokeTests;
    friend class rubia::test::AppBackendTests;
};

} // namespace rubia::runtime
