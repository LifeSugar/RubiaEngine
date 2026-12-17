#pragma once

#include <array>
#include <cstddef>
#include <imgui.h>

namespace rubia::editor
{

enum class EditorThemePreset
{
    Obsidian,
    Slate,
    Daylight,
    Count
};

enum class EditorThemeColor
{
    Background,
    Panel,
    Control,
    Hover,
    Border,
    Accent,
    Selection,
    Text,
    MutedText,
    Count
};

enum class EditorIcon
{
    Scene,
    Node,
    Model,
    Mesh,
    Submesh,
    Material,
    Texture,
    Shader,
    Folder,
    File
};

struct EditorThemeSettings
{
    EditorThemePreset preset = EditorThemePreset::Obsidian;
    std::array<std::array<float, 4>, static_cast<std::size_t>(EditorThemeColor::Count)> colors{};
};

[[nodiscard]] EditorThemeSettings makeEditorThemePreset(EditorThemePreset preset);
[[nodiscard]] const char* editorThemePresetName(EditorThemePreset preset);
[[nodiscard]] bool isLightTheme(const EditorThemeSettings& settings) noexcept;

// Initialize once before DPI scaling. Settings must outlive the ImGui context.
void applyEditorTheme(EditorThemeSettings& settings);
// Runtime changes only affect colors, preserving geometry and font scaling.
void applyEditorThemeColors(const EditorThemeSettings& settings);
[[nodiscard]] EditorThemeSettings* currentEditorThemeSettings();

// Named font lookup helpers (fall back to ImGui::GetIO().FontDefault).
[[nodiscard]] ImFont* editorFontBold();
[[nodiscard]] ImFont* editorFontMono();

// Crisp studio widgets preserving native ImGui interaction, navigation, and IDs.
bool editorButton(const char* label, const ImVec2& size = ImVec2(0, 0), bool primary = false);
bool beginEditorWindow(const char* title, bool* open = nullptr, ImGuiWindowFlags flags = 0);
bool editorSectionHeader(const char* label, bool defaultOpen = true);
void editorBadge(const char* text, const ImVec4& tint);
void drawEditorIcon(ImDrawList* drawList, ImVec2 center, float size, EditorIcon icon, ImU32 color);
void editorIconInline(EditorIcon icon, ImU32 color = 0);

} // namespace rubia::editor
