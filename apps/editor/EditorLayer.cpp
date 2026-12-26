#include "EditorLayer.hpp"

#include "EditorTheme.hpp"
#include "panels/PreferencesPanel.hpp"
#include "asset/AssetManager.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"
#include "scene/Scene.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>
#include <variant>

namespace rubia::editor
{
namespace
{

std::string summarizeSelection(const EditorSelection& selection,
                               const scene::Scene& scene,
                               const asset::AssetManager& assets)
{
    const auto& target = selection.target();
    if (std::holds_alternative<std::monostate>(target))
    {
        return "Ready";
    }
    if (const auto* node = std::get_if<SceneNodeTarget>(&target))
    {
        if (node->nodeIndex < scene.nodes().size())
        {
            const auto& name = scene.nodes()[node->nodeIndex].name;
            return "Node: " + (name.empty() ? "Unnamed SceneNode" : name);
        }
    }
    if (const auto* model = std::get_if<asset::ModelAssetHandle>(&target))
    {
        if (assets.contains(*model))
        {
            return "Model: " + assets.model(*model).name();
        }
    }
    if (const auto* modelNode = std::get_if<ModelNodeTarget>(&target))
    {
        if (assets.contains(modelNode->model) &&
            modelNode->nodeIndex < assets.model(modelNode->model).nodes().size())
        {
            const auto& name = assets.model(modelNode->model).nodes()[modelNode->nodeIndex].name;
            return "ModelNode: " + (name.empty() ? "Unnamed" : name);
        }
    }
    if (const auto* mesh = std::get_if<asset::MeshAssetHandle>(&target))
    {
        if (assets.contains(*mesh))
        {
            return "Mesh: " + assets.mesh(*mesh).name();
        }
    }
    if (const auto* submesh = std::get_if<SubmeshTarget>(&target))
    {
        return "Submesh #" + std::to_string(submesh->submeshIndex);
    }
    if (const auto* material = std::get_if<asset::MaterialAssetHandle>(&target))
    {
        if (assets.contains(*material))
        {
            return "Material: " + assets.material(*material).name();
        }
    }
    if (const auto* matTemplate = std::get_if<asset::MaterialTemplateAssetHandle>(&target))
    {
        if (assets.contains(*matTemplate))
        {
            return "Template: " + assets.materialTemplate(*matTemplate).name();
        }
    }
    if (const auto* texture = std::get_if<asset::TextureAssetHandle>(&target))
    {
        if (assets.contains(*texture))
        {
            return "Texture: " + assets.texture(*texture).name();
        }
    }
    return "Selected";
}

} // namespace

void EditorLayer::update(const ApplicationGuiContext& context)
{
    if (!browsed_)
    {
        assetController_.browse(std::filesystem::path(PROJECT_SOURCE_DIR) / "Assets");
        browsed_ = true;
    }
    assetController_.update(context.editorContext(), selection_);
}

ApplicationGuiFrameOutput EditorLayer::draw(const ApplicationGuiContext& context)
{
    ApplicationGuiFrameOutput output{};
    drawDockSpace(context);
    sceneViewportWidth_ = 0;
    sceneViewportHeight_ = 0;

    if (showSceneHierarchy_)
    {
        sceneHierarchyPanel_.draw(
            context.scene,
            context.assets,
            selection_,
            &showSceneHierarchy_,
            &assetController_);
    }
    if (showInspector_)
    {
        output.textureReimports = inspectorPanel_.draw(
            context.scene,
            context.assets,
            context.render,
            context.textureImports,
            selection_,
            &showInspector_,
            &assetController_);
    }
    if (showAssets_)
    {
        std::vector<importer::texture::TextureReimportRequest> assetReimports =
            assetBrowserPanel_.draw(
                context.assets,
                context.textureImports,
                selection_,
                &showAssets_,
                &assetController_);
        output.textureReimports.insert(
            output.textureReimports.end(),
            std::make_move_iterator(assetReimports.begin()),
            std::make_move_iterator(assetReimports.end()));
    }
    if (showSceneViewport_)
    {
        output.sceneAspectRatio = drawSceneViewport(context);
    }
    if (showRendererStats_)
    {
        drawRendererStats(context);
    }
    if (showConsole_)
    {
        consolePanel_.draw(&showConsole_);
    }
    if (showPreferences_)
    {
        drawPreferencesPanel(&showPreferences_);
    }
    if (showStatusBar_)
    {
        const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
        drawStatusBar(context, 22.0f * scale);
    }

    output.sceneFocus = assetController_.takeFocus();
    return output;
}

void EditorLayer::drawDockSpace(const ApplicationGuiContext& context)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    const float statusHeight = showStatusBar_ ? 22.0f * scale : 0.0f;

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, std::max(1.0f, viewport->WorkSize.y - statusHeight)));
    ImGui::SetNextWindowViewport(viewport->ID);

    constexpr ImGuiDockNodeFlags dockspaceFlags = ImGuiDockNodeFlags_PassthruCentralNode;
    const ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("EditorDockSpaceHost", nullptr, windowFlags);
    ImGui::PopStyleVar(3);

    bool resetLayout = false;
    if (ImGui::BeginMenuBar())
    {
        ImGui::PushFont(editorFontBold(), 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
        const bool rubiaMenuOpen = ImGui::BeginMenu("RUBIA");
        ImGui::PopStyleColor();
        ImGui::PopFont();
        if (rubiaMenuOpen)
        {
            if (ImGui::MenuItem("Preferences..."))
            {
                showPreferences_ = true;
                ImGui::SetWindowFocus("Preference");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Scene Hierarchy", nullptr, &showSceneHierarchy_);
            ImGui::MenuItem("Inspector", nullptr, &showInspector_);
            ImGui::MenuItem("Assets", nullptr, &showAssets_);
            ImGui::MenuItem("Console", nullptr, &showConsole_);
            ImGui::MenuItem("Scene Viewport", nullptr, &showSceneViewport_);
            ImGui::Separator();
            ImGui::MenuItem("Viewport HUD", nullptr, &showViewportHud_);
            ImGui::MenuItem("Status Bar", nullptr, &showStatusBar_);
            ImGui::MenuItem("Renderer Stats Window", nullptr, &showRendererStats_);
            ImGui::Separator();
            resetLayout = ImGui::MenuItem("Reset Layout");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Theme"))
        {
            if (EditorThemeSettings* settings = currentEditorThemeSettings())
            {
                for (int i = 0; i < static_cast<int>(EditorThemePreset::Count); ++i)
                {
                    const auto preset = static_cast<EditorThemePreset>(i);
                    const bool active = settings->preset == preset;
                    if (ImGui::MenuItem(editorThemePresetName(preset), nullptr, active))
                    {
                        *settings = makeEditorThemePreset(preset);
                        applyEditorThemeColors(*settings);
                        ImGui::MarkIniSettingsDirty();
                    }
                }
                ImGui::Separator();
            }
            if (ImGui::MenuItem("Customize Colors..."))
            {
                showPreferences_ = true;
                ImGui::SetWindowFocus("Preference");
            }
            ImGui::EndMenu();
        }

        // Right-aligned subtle scene title in menu bar
        const char* sceneTitle = context.scene.name().empty()
            ? "Untitled Scene"
            : context.scene.name().c_str();
        const float titleX = ImGui::GetWindowWidth() - ImGui::CalcTextSize(sceneTitle).x - 10.0f * scale;
        if (titleX > ImGui::GetCursorPosX() + 16.0f * scale)
        {
            ImGui::SetCursorPosX(titleX);
            ImGui::TextDisabled("%s", sceneTitle);
        }

        ImGui::EndMenuBar();
    }

    // Version the compact studio layout once; subsequent custom docking is persisted.
    const ImGuiID dockspaceId = ImGui::GetID("EditorMainDockSpaceV3");
    if (resetLayout)
    {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        showSceneHierarchy_ = showInspector_ = showAssets_ = true;
        showSceneViewport_ = showConsole_ = true;
        showViewportHud_ = showStatusBar_ = true;
        showRendererStats_ = false;
    }
    if (ImGui::DockBuilderGetNode(dockspaceId) == nullptr)
    {
        ImGui::DockBuilderAddNode(dockspaceId, dockspaceFlags | ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetContentRegionAvail());

        ImGuiID center = dockspaceId;
        const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);
        const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.26f, nullptr, &center);
        const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.21f, nullptr, &center);

        ImGui::DockBuilderDockWindow("Scene Hierarchy", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Assets", bottom);
        ImGui::DockBuilderDockWindow("Console", bottom);
        ImGui::DockBuilderDockWindow("Renderer Stats", bottom);
        ImGui::DockBuilderDockWindow("Scene Viewport", center);
        ImGui::DockBuilderFinish(dockspaceId);
    }

    ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), dockspaceFlags);
    ImGui::End();
}

void EditorLayer::drawStatusBar(const ApplicationGuiContext& context, float height)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);

    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + viewport->WorkSize.y - height));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, height));
    ImGui::SetNextWindowViewport(viewport->ID);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 2.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));

    if (ImGui::Begin("##RubiaStatusBar", nullptr, flags))
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 winPos = ImGui::GetWindowPos();
        draw->AddLine(
            winPos,
            ImVec2(winPos.x + ImGui::GetWindowWidth(), winPos.y),
            ImGui::GetColorU32(ImGuiCol_Border),
            1.0f);

        const std::string statusText = !assetController_.message().empty()
            ? assetController_.message()
            : summarizeSelection(selection_, context.scene, context.assets);
        ImGui::TextDisabled("%s", statusText.c_str());

        const ImGuiIO& io = ImGui::GetIO();
        const float frameMs = io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f;
        const EditorThemeSettings* theme = currentEditorThemeSettings();
        const char* presetLabel = theme ? editorThemePresetName(theme->preset) : "Obsidian";

        char metrics[128];
        if (sceneViewportWidth_ > 0 && sceneViewportHeight_ > 0)
        {
            std::snprintf(metrics, sizeof(metrics), "%ux%u  |  %.0f FPS  |  %.2f ms  |  %s",
                          sceneViewportWidth_, sceneViewportHeight_,
                          io.Framerate, frameMs, presetLabel);
        }
        else
        {
            std::snprintf(metrics, sizeof(metrics), "%.0f FPS  |  %.2f ms  |  %s",
                          io.Framerate, frameMs, presetLabel);
        }

        ImGui::PushFont(editorFontMono(), 0.0f);
        const float metricsWidth = ImGui::CalcTextSize(metrics).x;
        const float rightX = ImGui::GetWindowWidth() - metricsWidth - 10.0f * scale;
        if (rightX > ImGui::GetCursorPosX() + 12.0f * scale)
        {
            ImGui::SameLine(rightX);
            ImGui::TextDisabled("%s", metrics);
        }
        ImGui::PopFont();
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

std::optional<float> EditorLayer::drawSceneViewport(const ApplicationGuiContext& context)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool visible = beginEditorWindow(
        "Scene Viewport",
        &showSceneViewport_,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    if (!visible)
    {
        ImGui::End();
        return std::nullopt;
    }

    const ImVec2 viewportOrigin = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    if (available.x > 0.0f && available.y > 0.0f)
    {
        const ImVec2 framebufferScale = ImGui::GetWindowViewport()->FramebufferScale;
        renderWidth = std::max(1u, static_cast<uint32_t>(available.x * framebufferScale.x + 0.5f));
        renderHeight = std::max(1u, static_cast<uint32_t>(available.y * framebufferScale.y + 0.5f));
        sceneViewportWidth_ = renderWidth;
        sceneViewportHeight_ = renderHeight;
        context.render.resizeSceneViewport(renderWidth, renderHeight);
    }

    const render::ApplicationGuiRenderFrame renderFrame = context.render.currentFrame();
    if (available.x > 0.0f && available.y > 0.0f && renderFrame.sceneViewport)
    {
        const ImTextureID textureId = static_cast<ImTextureID>(renderFrame.sceneViewport.textureId);
        ImGui::Image(ImTextureRef(textureId), available);
    }
    else if (available.x > 0.0f && available.y > 0.0f)
    {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddRectFilled(
            viewportOrigin,
            ImVec2(viewportOrigin.x + available.x, viewportOrigin.y + available.y),
            ImGui::GetColorU32(ImGuiCol_ChildBg));
        const char* message = "Scene preview unavailable";
        const ImVec2 textSize = ImGui::CalcTextSize(message);
        drawList->AddText(
            ImVec2(viewportOrigin.x + std::max(0.0f, (available.x - textSize.x) * 0.5f),
                   viewportOrigin.y + std::max(0.0f, (available.y - textSize.y) * 0.5f)),
            ImGui::GetColorU32(ImGuiCol_TextDisabled),
            message);
        ImGui::Dummy(available);
    }

    // Translucent floating Viewport HUD overlays (zero wasted chrome bars).
    if (showViewportHud_ && available.x > 120.0f && available.y > 48.0f)
    {
        const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
        const float margin = 8.0f * scale;
        const float padX = 7.0f * scale;
        const float padY = 3.0f * scale;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const ImU32 hudBg = IM_COL32(18, 20, 24, 195);
        const ImU32 hudBorder = IM_COL32(255, 255, 255, 28);
        const ImU32 hudText = IM_COL32(232, 236, 242, 240);
        const ImU32 hudMuted = IM_COL32(165, 174, 188, 220);

        // Top-left compact tool pill: [Frame] + scene object count
        ImGui::SetCursorScreenPos(ImVec2(viewportOrigin.x + margin, viewportOrigin.y + margin));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.12f, 0.15f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.22f, 0.27f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.94f, 0.96f, 1.0f));
        if (ImGui::SmallButton("Frame"))
        {
            assetController_.frameScene();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Frame all objects in the active scene");
        }
        ImGui::PopStyleColor(4);

        const ImVec2 btnMax = ImGui::GetItemRectMax();
        const ImVec2 btnMin = ImGui::GetItemRectMin();
        drawList->AddRect(btnMin, btnMax, hudBorder, 3.0f);

        char sceneBadge[96];
        std::snprintf(sceneBadge, sizeof(sceneBadge), "%s  (%zu)",
                      context.scene.name().empty() ? "Untitled" : context.scene.name().c_str(),
                      context.scene.nodes().size());
        const ImVec2 badgeTextSize = ImGui::CalcTextSize(sceneBadge);
        const ImVec2 badgeMin(btnMax.x + 5.0f * scale, btnMin.y);
        const ImVec2 badgeMax(badgeMin.x + badgeTextSize.x + padX * 2.0f, btnMax.y);
        if (badgeMax.x < viewportOrigin.x + available.x - margin)
        {
            drawList->AddRectFilled(badgeMin, badgeMax, hudBg, 3.0f);
            drawList->AddRect(badgeMin, badgeMax, hudBorder, 3.0f);
            drawList->AddText(
                ImVec2(badgeMin.x + padX, badgeMin.y + (badgeMax.y - badgeMin.y - badgeTextSize.y) * 0.5f),
                hudMuted,
                sceneBadge);
        }

        // Top-right compact tabular performance HUD
        const ImGuiIO& io = ImGui::GetIO();
        const float frameMs = io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f;
        char perf[96];
        std::snprintf(perf, sizeof(perf), "%ux%u | %.0f FPS | %.2f ms",
                      renderWidth, renderHeight, io.Framerate, frameMs);
        ImGui::PushFont(editorFontMono(), 0.0f);
        const ImVec2 perfSize = ImGui::CalcTextSize(perf);
        const ImVec2 perfMax(viewportOrigin.x + available.x - margin, btnMax.y);
        const ImVec2 perfMin(perfMax.x - perfSize.x - padX * 2.0f, btnMin.y);
        if (perfMin.x > badgeMax.x + 8.0f * scale)
        {
            drawList->AddRectFilled(perfMin, perfMax, hudBg, 3.0f);
            drawList->AddRect(perfMin, perfMax, hudBorder, 3.0f);
            drawList->AddText(
                ImVec2(perfMin.x + padX, perfMin.y + (perfMax.y - perfMin.y - perfSize.y) * 0.5f),
                hudText,
                perf);
        }
        ImGui::PopFont();
        static_cast<void>(padY);
    }

    ImGui::End();
    if (available.x <= 0.0f || available.y <= 0.0f)
    {
        return std::nullopt;
    }
    return static_cast<float>(renderWidth) / static_cast<float>(renderHeight);
}

void EditorLayer::drawRendererStats(const ApplicationGuiContext& context)
{
    static_cast<void>(context);
    if (!beginEditorWindow("Renderer Stats", &showRendererStats_))
    {
        ImGui::End();
        return;
    }

    const ImGuiIO& io = ImGui::GetIO();
    const float frameMs = io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f;
    ImGui::PushFont(editorFontMono(), 0.0f);
    if (sceneViewportWidth_ > 0 && sceneViewportHeight_ > 0)
    {
        ImGui::Text("Viewport  %u x %u", sceneViewportWidth_, sceneViewportHeight_);
    }
    else
    {
        ImGui::TextDisabled("Viewport  unavailable");
    }
    ImGui::Text("Frame     %.3f ms (%.1f FPS)", frameMs, io.Framerate);
    ImGui::PopFont();
    ImGui::End();
}

} // namespace rubia::editor
