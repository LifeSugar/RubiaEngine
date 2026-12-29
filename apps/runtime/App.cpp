#include "App.hpp"
#include "backend/VulkanApplicationBackend.hpp"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "AppIcon.hpp"
#include "texture/StbImageDecoder.hpp"

#include "render/RenderFrameBuilder.hpp"

#include <iterator>
#include <stdexcept>

namespace rubia::runtime
{

#ifdef RUBIA_ENABLE_IMGUI_DEBUG
std::unique_ptr<DebugOverlay> makeDebugOverlay(GLFWwindow*, VulkanApplicationBackend&);
#endif

App::~App()
{
    cleanup();
}

void App::setPreferIntegratedGPU(bool enabled)
{
    preferIntegratedGpu = enabled;
}

bool App::supportsDebugOverlay() noexcept
{
#ifdef RUBIA_ENABLE_IMGUI_DEBUG
    return true;
#else
    return false;
#endif
}

void App::run(const RunConfig& config)
{
    try
    {
        initWindow(config);
        initBackend(config);
        setupCamera();
        mainLoop();
    }
    catch (...)
    {
        cleanup();
        throw;
    }
    cleanup();
}

void App::initWindow(const RunConfig& config, bool visible)
{
    if (config.windowWidth == 0 || config.windowHeight == 0 ||
        config.windowTitle.empty())
    {
        throw std::invalid_argument("App run config contains an invalid window");
    }

    platform::glfw::Window::CreateInfo createInfo{};
    createInfo.width = config.windowWidth;
    createInfo.height = config.windowHeight;
    createInfo.title = config.windowTitle;
    createInfo.visible = visible;
    window.create(createInfo);
    auto icon = importer::texture::StbImageDecoder{}.decodeMemory(
        {std::begin(kAppIconPng), std::end(kAppIconPng)}, "Rubia icon");
    GLFWimage windowIcon{static_cast<int>(icon.width), static_cast<int>(icon.height),
        reinterpret_cast<unsigned char*>(icon.payload.data())};
    glfwSetWindowIcon(window.nativeHandle(), 1, &windowIcon);
}

void App::initBackend(const RunConfig& config)
{
    if (backend_) throw std::logic_error("application backend is already initialized");
    BackendConfig backendConfig;
    backendConfig.outputMode = config.outputMode;
    backendConfig.resourcePreparation = config.resourcePreparation;
    backendConfig.framesInFlight = kMaxFramesInFlight;
    backendConfig.validation = kEnableValidationLayers;
    backendConfig.preferIntegratedGpu = preferIntegratedGpu;
    // The application composition root is the only place selecting an API.
    switch (config.graphicsApi)
    {
    case GraphicsApi::Vulkan:
    {
        auto backend = std::make_unique<VulkanApplicationBackend>(window, backendConfig);
        if (config.debugOverlay)
        {
#ifdef RUBIA_ENABLE_IMGUI_DEBUG
            overlay_ = makeDebugOverlay(window.nativeHandle(), *backend);
#else
            throw std::runtime_error("Rebuild with RUBIA_ENABLE_IMGUI_DEBUG=ON to use --debug-overlay");
#endif
        }
        backend_ = std::move(backend);
        break;
    }
    case GraphicsApi::Direct3D12:
        throw std::runtime_error("Direct3D12 application backend is not implemented");
    case GraphicsApi::Metal:
        throw std::runtime_error("Metal application backend is not implemented");
    case GraphicsApi::OpenGL:
        throw std::runtime_error("OpenGL application backend is not implemented");
    default:
        throw std::invalid_argument("unknown graphics API");
    }
    resourcePreparation_ = std::make_unique<render::ResourcePreparationSession>(
        backend_->preparationHost(), renderAssets);
}

void App::cleanup()
{
    if (resourcePreparation_) resourcePreparation_->cancelAll();
    discardContentLoading();
    contentLoadStatus_ = {};
    if (backend_) backend_->waitIdle();
    overlay_.reset();
    resourcePreparation_.reset();
    if (backend_) backend_->shutdown();
    renderAssets.reset();
    scene.reset();
    textureImports.reset();
    assetManager.reset();
    demoContent = {};
    backend_.reset();
    window.reset();
    presentationReconfigureRequested_ = false;
    lastFramebufferResizeTime = 0;
}

void App::setupCamera()
{
    camera.setPosition(math::Vec3(0.0f, 1.0f, 0.5f));
    camera.setRotation(math::Vec3(-60.0f, 0.0f, 0.0f));
    const auto extent = backend_->extent();
    camera.setAspect(
        static_cast<float>(extent.width) /
        static_cast<float>(extent.height));
}

const render::GuiOverlay* App::drawOverlay(std::size_t draws)
{
    if (!overlay_) return nullptr;
    return overlay_->draw(backend_->extent(), contentLoadStatus_, draws);
}

render::RenderFrame App::makeRenderFrame()
{
    camera.Update();
    return buildRenderFrame(
        scene,
        assetManager,
        camera.makeRenderView());
}

} // namespace rubia::runtime
