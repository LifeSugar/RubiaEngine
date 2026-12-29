#include "DebugOverlay.hpp"
#include "backend/VulkanApplicationBackend.hpp"
#include "imgui/GlfwGuiPlatform.hpp"
#include "imgui/ImGuiLayer.hpp"
#include "imgui/VulkanGuiRenderer.hpp"

#include <imgui.h>

namespace rubia::runtime
{
namespace
{
class ImGuiDebugOverlay final : public DebugOverlay
{
public:
    ImGuiDebugOverlay(GLFWwindow* window, VulkanApplicationBackend& backend)
        : layer_({integration::imgui::makeGlfwGuiPlatform(
                      window, integration::imgui::GlfwGuiClientApi::Vulkan),
                  std::make_unique<integration::imgui::VulkanGuiRenderer>(
                      backend.context(), backend.renderer())})
    {
    }

    const render::GuiOverlay* draw(platform::Extent2D extent, const ContentLoadStatus& status,
                                   std::size_t visibleDraws) override
    {
        layer_.beginFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) visible_ = !visible_;
        if (visible_)
        {
            ImGui::SetNextWindowPos({12, 12}, ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0.84f);
            constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin("Runtime diagnostics", nullptr, flags))
            {
                const float fps = ImGui::GetIO().Framerate;
                ImGui::TextColored({0.45f, 0.85f, 1.0f, 1.0f}, "RUBIA   /   Vulkan   [F3]");
                ImGui::Text("%.1f FPS    %.2f ms", fps, fps > 0 ? 1000.0f / fps : 0.0f);
                ImGui::Text("%u x %u    %zu draws", extent.width, extent.height, visibleDraws);
                ImGui::TextUnformatted(status.message.c_str());
                if (status.total > 0)
                    ImGui::ProgressBar(float(status.completed) / float(status.total), {180, 4}, "");
            }
            ImGui::End();
        }
        const auto* overlay = layer_.endFrame();
        return visible_ ? overlay : nullptr;
    }

    void reconfigure() override { layer_.reconfigureRenderer(); }

private:
    integration::imgui::ImGuiLayer layer_;
    bool visible_ = true;
};
} // namespace

std::unique_ptr<DebugOverlay> makeDebugOverlay(GLFWwindow* window, VulkanApplicationBackend& backend)
{
    return std::make_unique<ImGuiDebugOverlay>(window, backend);
}
} // namespace rubia::runtime
