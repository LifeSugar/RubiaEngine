#include "App.hpp"

namespace rubia::runtime
{

void App::requestPresentationReconfigure()
{
    presentationReconfigureRequested_ = true;
    lastFramebufferResizeTime = platform::glfw::Window::time();
}

bool App::isPresentationReconfigureDue() const
{
    const auto extent = window.framebufferExtent();
    return extent.width > 0 &&
        extent.height > 0 &&
        platform::glfw::Window::time() - lastFramebufferResizeTime >=
            kPresentationResizeDebounceSeconds;
}

void App::reconfigurePresentation()
{
    auto extent = window.framebufferExtent();
    while (extent.width == 0 || extent.height == 0)
    {
        if (window.shouldClose())
        {
            return;
        }
        window.waitEvents();
        extent = window.framebufferExtent();
    }

    backend_->waitIdle();
    backend_->resize(extent);
    if (overlay_) overlay_->reconfigure();

    const auto renderExtent = backend_->extent();
    camera.setAspect(
        static_cast<float>(renderExtent.width) /
        static_cast<float>(renderExtent.height));

    presentationReconfigureRequested_ = false;
}

} // namespace rubia::runtime
