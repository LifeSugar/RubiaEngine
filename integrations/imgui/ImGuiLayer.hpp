#pragma once

#include "imgui/GuiBackend.hpp"

struct ImGuiContext;

namespace rubia::integration::imgui
{

/// Owns the Dear ImGui context and injected platform/rendering backends.
class ImGuiLayer final
{
public:
    struct CreateInfo
    {
        std::unique_ptr<GuiPlatformBackend> platform;
        std::unique_ptr<GuiRendererBackend> renderer;
    };

    ImGuiLayer() = default;
    explicit ImGuiLayer(CreateInfo createInfo);
    ~ImGuiLayer();

    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;
    ImGuiLayer(ImGuiLayer&&) = delete;
    ImGuiLayer& operator=(ImGuiLayer&&) = delete;

    void create(CreateInfo createInfo);
    void reset() noexcept;

    /// Starts one Dear ImGui frame after window events have been processed.
    void beginFrame();
    /// Finalizes and prepares the UI; the borrowed overlay lasts until next frame.
    [[nodiscard]] const render::GuiOverlay* endFrame();

    /// Caller has completed GPU work.
    void reconfigureRenderer();
    GuiRendererBackend& rendererBackend();

    [[nodiscard]] explicit operator bool() const noexcept;

private:
    void makeContextCurrent() const noexcept;

    ImGuiContext* imguiContext_ = nullptr;
    bool platformBackendInitialized_ = false;
    std::unique_ptr<GuiPlatformBackend> platformBackend_;
    std::unique_ptr<GuiRendererBackend> rendererBackend_;
};

} // namespace rubia::integration::imgui
