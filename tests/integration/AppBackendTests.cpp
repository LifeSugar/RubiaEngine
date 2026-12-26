#include "App.hpp"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace rubia::test
{
namespace
{
void require(bool condition, const char* message)
{ if (!condition) throw std::runtime_error(message); }
struct State
{
    std::vector<std::string> events;
    GLFWwindow* window = nullptr;
    bool scene = false;
    int frames = 0, sceneFrames = 0, guiFrames = 0, resizes = 0;
};
struct Overlay final : runtime::DebugOverlay, render::GuiOverlay
{
    State& state;
    explicit Overlay(State& state) : state(state) {}
    ~Overlay() override { state.events.push_back("overlay shutdown"); }
    const render::GuiOverlay* draw(platform::Extent2D size, const runtime::ContentLoadStatus&,
                                   std::size_t) override
    {
        require(size.width && size.height, "invalid diagnostics extent");
        return this;
    }
    void reconfigure() override { state.events.push_back("overlay resize"); }
    void record(render::GuiCommandContext&) const override { state.events.push_back("overlay record"); }
};
// A non-Vulkan implementation exercises the actual App loop/resize/cleanup.
struct Backend final : runtime::ApplicationBackend, render::ResourcePreparationHost
{
    State& state;
    bool initialized = true;
    platform::Extent2D size{320, 240};
    explicit Backend(State& state) : state(state) {}
    ~Backend() override { state.events.push_back("backend destroyed"); }
    bool ready() const noexcept override { return initialized; }
    ShaderTarget shaderTarget() const override { return {ShaderBackend::Vulkan, "spirv_1_3"}; }
    void waitIdle() const override { state.events.push_back("idle"); }
    void shutdown() noexcept override { initialized = false; state.events.push_back("backend shutdown"); }
    platform::Extent2D extent() const noexcept override { return size; }
    void resize(platform::Extent2D extent) override
    {
        require(extent.width && extent.height, "zero extent reached backend resize");
        require(!state.events.empty() && state.events.back() == "idle", "resize preceded idle");
        size = extent; ++state.resizes; state.events.push_back("resize");
    }
    render::RenderResult draw(const render::GuiOverlay* gui)
    {
        render::GuiCommandContext commands;
        if (gui) gui->record(commands);
        ++state.frames;
        if (state.frames == 4) glfwSetWindowShouldClose(state.window, GLFW_TRUE);
        const render::RenderResult results[] = {render::RenderResult::Skipped,
            render::RenderResult::NeedsResize, render::RenderResult::RenderedNeedsResize,
            render::RenderResult::Rendered};
        return results[state.frames - 1];
    }
    render::RenderResult render(const render::RenderFrame&, const render::RenderAssetStore&,
        const render::GuiOverlay* gui) override { ++state.sceneFrames; return draw(gui); }
    render::RenderResult renderGui(const render::GuiOverlay* gui) override
    { ++state.guiFrames; return draw(gui); }
    bool sceneReady() const noexcept override { return state.scene; }
    void beginScenePreparation(render::RenderAssetStore&, render::SceneResourceRequest) override {}
    render::ScenePreparationStatus scenePreparationStatus() const override { return {}; }
    void activatePreparedScene() override {}
    void cancelScenePreparation() noexcept override {}
    render::ResourcePreparationHost& preparationHost() noexcept override { return *this; }
    bool canPrepareResources() const noexcept override { return false; }
    render::ResourcePreparationService& resourcePreparationService() override
    { throw std::logic_error("unused preparation service"); }
    void advanceResourcePreparation() override {}
    void createPreparedSceneResources(std::shared_ptr<const render::PreparedMaterialTemplate>,
        std::shared_ptr<const render::PreparedShaderProgram>, uint32_t) override {}
    render::PipelinePreparationResult prewarmScenePipelines(const render::RenderAssetStore&,
        const std::vector<asset::MaterialAssetHandle>&) override { return {}; }
    render::PipelinePreparationStatus pipelinePreparationStatus(render::PipelinePreparationTicket) const override { return {}; }
    void cancelPipelinePreparation(render::PipelinePreparationTicket) override {}
    void releasePipelinePreparation(render::PipelinePreparationTicket) override {}
    void releasePreparedSceneResources() noexcept override {}
};
}
class AppBackendTests
{
public:
    static void run()
    {
        for (bool diagnostics : {false, true})
        for (bool scene : {false, true})
        {
            State state;
            state.scene = scene;
            runtime::App app;
            runtime::App::RunConfig config;
            config.windowWidth = 320; config.windowHeight = 240;
            app.initWindow(config, false);
            state.window = app.window.nativeHandle();
            app.backend_ = std::make_unique<Backend>(state);
            app.resourcePreparation_ = std::make_unique<render::ResourcePreparationSession>(
                app.backend_->preparationHost(), app.renderAssets);
            app.scene.create({"Test scene", {}});
            app.setupCamera();
            if (diagnostics) app.overlay_ = std::make_unique<Overlay>(state);
            app.mainLoop();
            require(std::count(state.events.begin(), state.events.end(), "overlay record") ==
                        (diagnostics ? 4 : 0), "unexpected overlay draw count");
            require(std::count(state.events.begin(), state.events.end(), "overlay resize") ==
                        (diagnostics ? 2 : 0), "unexpected overlay resize count");
            require(state.frames == 4 && state.resizes == 2, "frame outcomes did not drive presentation reconfiguration");
            require(state.sceneFrames == (scene ? 4 : 0) && state.guiFrames == (scene ? 0 : 4),
                "App chose the wrong scene/GUI render path");
            app.cleanup();
            const auto overlayEnd = std::find(state.events.begin(), state.events.end(), "overlay shutdown");
            const auto backendEnd = std::find(state.events.begin(), state.events.end(), "backend shutdown");
            const auto deviceEnd = std::find(state.events.begin(), state.events.end(), "backend destroyed");
            require((diagnostics ? overlayEnd < backendEnd : overlayEnd == state.events.end()) &&
                        backendEnd < deviceEnd && deviceEnd != state.events.end(),
                    "overlay/renderer/device shutdown order is invalid");
            require(!app.backend_ && !app.resourcePreparation_ && !app.window, "cleanup retained the backend session");
        }
        for (auto api : {runtime::GraphicsApi::Direct3D12, runtime::GraphicsApi::Metal, runtime::GraphicsApi::OpenGL})
        {
            runtime::App app;
            runtime::App::RunConfig config;
            config.graphicsApi = api;
            bool rejected = false;
            try { app.initBackend(config); } catch (const std::runtime_error&) { rejected = true; }
            require(rejected && !app.backend_, "unimplemented API silently selected a backend");
        }
    }
};
}
int main()
{
    try { rubia::test::AppBackendTests::run(); std::cout << "Application backend boundary tests passed\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
