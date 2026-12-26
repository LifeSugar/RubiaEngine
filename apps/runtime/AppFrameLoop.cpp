#include "App.hpp"

namespace rubia::runtime
{
void App::mainLoop()
{
    while (!window.shouldClose())
    {
        window.pollEvents();
        if (window.shouldClose()) break;

        if (window.consumeFramebufferResize())
        {
            requestPresentationReconfigure();
        }

        if (presentationReconfigureRequested_)
        {
            if (!isPresentationReconfigureDue())
            {
                // During an interactive resize, avoid repeatedly destroying and
                // recreating GPU resources.
                window.waitEventsTimeout(0.016);
                continue;
            }

            reconfigurePresentation();
            if (window.shouldClose()) break;
        }

        resourcePreparation_->advance();
        updateContentLoading();
        render::RenderResult renderResult;
        if (backend_->sceneReady())
        {
            const auto frame = makeRenderFrame();
            renderResult = backend_->render(frame, renderAssets, drawOverlay(frame.renderList.size()));
        }
        else
        {
            renderResult = backend_->renderGui(drawOverlay());
        }
        if (render::needsResize(renderResult))
        {
            requestPresentationReconfigure();
        }
    }
}

}
