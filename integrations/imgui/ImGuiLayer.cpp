#include "ImGuiLayer.hpp"

#include <imgui.h>
#include <stdexcept>
#include <utility>

namespace rubia::integration::imgui
{

ImGuiLayer::ImGuiLayer(CreateInfo createInfo)
{
    create(std::move(createInfo));
}

ImGuiLayer::~ImGuiLayer()
{
    reset();
}

void ImGuiLayer::create(CreateInfo createInfo)
{
    if (!createInfo.platform || !createInfo.renderer)
        throw std::invalid_argument("ImGuiLayer requires platform and renderer backends");

    reset();
    platformBackend_ = std::move(createInfo.platform);
    rendererBackend_ = std::move(createInfo.renderer);

    try
    {
        IMGUI_CHECKVERSION();
        imguiContext_ = ImGui::CreateContext();
        makeContextCurrent();

        ImGui::GetIO().IniFilename = nullptr;
        ImGui::StyleColorsDark();

        platformBackend_->initialize(imguiContext_);
        platformBackendInitialized_ = true;
        const float contentScale = platformBackend_->contentScale();
        if (contentScale > 0.0f && contentScale != 1.0f)
        {
            ImGui::GetStyle().ScaleAllSizes(contentScale);
            ImGui::GetStyle().FontScaleDpi = contentScale;
        }

        rendererBackend_->initialize(imguiContext_);
    }
    catch (...)
    {
        reset();
        throw;
    }
}

void ImGuiLayer::reset() noexcept
{
    makeContextCurrent();
    if (rendererBackend_) rendererBackend_->shutdown();
    rendererBackend_.reset();

    if (platformBackendInitialized_)
    {
        platformBackend_->shutdown();
        platformBackendInitialized_ = false;
    }
    platformBackend_.reset();
    if (imguiContext_ != nullptr)
    {
        ImGui::DestroyContext(imguiContext_);
        imguiContext_ = nullptr;
    }
}

void ImGuiLayer::beginFrame()
{
    if (!*this)
    {
        throw std::logic_error("cannot begin an uninitialized ImGui frame");
    }

    makeContextCurrent();
    rendererBackend_->newFrame();
    platformBackend_->newFrame();
    ImGui::NewFrame();
}

const render::GuiOverlay* ImGuiLayer::endFrame()
{
    if (!*this)
    {
        throw std::logic_error("cannot end an uninitialized ImGui frame");
    }

    makeContextCurrent();
    ImGui::Render();
    rendererBackend_->prepare(ImGui::GetDrawData());
    return rendererBackend_.get();
}

void ImGuiLayer::reconfigureRenderer()
{
    if (!*this) throw std::logic_error("cannot reconfigure an uninitialized GUI layer");
    makeContextCurrent();
    rendererBackend_->reconfigure();
}

integration::imgui::GuiRendererBackend& ImGuiLayer::rendererBackend()
{
    if (!*this) throw std::logic_error("GUI renderer backend is unavailable");
    return *rendererBackend_;
}

ImGuiLayer::operator bool() const noexcept
{
    return imguiContext_ && platformBackendInitialized_ && rendererBackend_ && rendererBackend_->ready();
}

void ImGuiLayer::makeContextCurrent() const noexcept
{
    if (imguiContext_ != nullptr)
    {
        ImGui::SetCurrentContext(imguiContext_);
    }
}

} // namespace rubia::integration::imgui
