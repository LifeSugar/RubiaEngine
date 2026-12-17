#include "panels/PreferencesPanel.hpp"

#include "EditorTheme.hpp"
#include "inspectors/InspectorWidgets.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>

namespace rubia::editor
{

void drawPreferencesPanel(bool* open)
{
    EditorThemeSettings* settings = currentEditorThemeSettings();
    if (settings == nullptr)
    {
        return;
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    ImGui::SetNextWindowSize(
        ImVec2(std::min(440.0f * scale, viewport->WorkSize.x),
               std::min(430.0f * scale, viewport->WorkSize.y)),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (!beginEditorWindow("Preference", open, ImGuiWindowFlags_NoDocking))
    {
        ImGui::End();
        return;
    }

    bool changed = false;
    if (ImGui::BeginTabBar("##PreferenceSections"))
    {
        if (ImGui::BeginTabItem("Appearance"))
        {
            ImGui::TextDisabled(ImGui::GetIO().IniFilename
                ? "Changes apply live and persist automatically."
                : "Changes apply live for this session.");

            if (editorSectionHeader("Theme Preset", true))
            {
                if (widgets::beginPropertyGrid("##ThemePresetGrid", 0.34f))
                {
                    if (widgets::beginPropertyRow("Preset", true))
                    {
                        if (ImGui::BeginCombo("##ThemePreset", editorThemePresetName(settings->preset)))
                        {
                            for (int index = 0; index < static_cast<int>(EditorThemePreset::Count); ++index)
                            {
                                const auto preset = static_cast<EditorThemePreset>(index);
                                const bool selected = settings->preset == preset;
                                if (ImGui::Selectable(editorThemePresetName(preset), selected))
                                {
                                    *settings = makeEditorThemePreset(preset);
                                    changed = true;
                                }
                                if (selected)
                                {
                                    ImGui::SetItemDefaultFocus();
                                }
                            }
                            ImGui::EndCombo();
                        }
                        widgets::endPropertyRow();
                    }
                    widgets::endPropertyGrid();
                }
            }

            if (editorSectionHeader("Palette Tokens", true))
            {
                constexpr const char* kLabels[] = {
                    "Wells / Canvas",
                    "Panels",
                    "Controls",
                    "Hover",
                    "Borders",
                    "Accent",
                    "Selection",
                    "Text",
                    "Muted Text"};
                static_assert(sizeof(kLabels) / sizeof(kLabels[0]) ==
                              static_cast<std::size_t>(EditorThemeColor::Count));

                if (widgets::beginPropertyGrid("##ThemeColorsGrid", 0.34f))
                {
                    for (std::size_t index = 0; index < settings->colors.size(); ++index)
                    {
                        if (widgets::beginPropertyRow(kLabels[index], true))
                        {
                            ImGui::PushFont(editorFontMono(), 0.0f);
                            changed |= ImGui::ColorEdit3(
                                "##Color",
                                settings->colors[index].data(),
                                ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_NoOptions);
                            ImGui::PopFont();
                            widgets::endPropertyRow();
                        }
                    }
                    widgets::endPropertyGrid();
                }
            }

            ImGui::Spacing();
            if (editorButton("Reset Preset Defaults", ImVec2(-1.0f, 0.0f)))
            {
                *settings = makeEditorThemePreset(settings->preset);
                changed = true;
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
    if (changed)
    {
        applyEditorThemeColors(*settings);
        ImGui::MarkIniSettingsDirty();
    }
}

} // namespace rubia::editor
