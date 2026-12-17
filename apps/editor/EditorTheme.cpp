#include "EditorTheme.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace rubia::editor
{
namespace
{

// Version appearance separately from docking so older light-only themes migrate cleanly.
constexpr const char* kSettingsType = "RubiaStudioThemeV1";

ImFont* findNamedFont(const char* name)
{
    ImGuiIO& io = ImGui::GetIO();
    for (ImFont* font : io.Fonts->Fonts)
    {
        if (font && std::strcmp(font->GetDebugName(), name) == 0)
        {
            return font;
        }
    }
    return io.FontDefault;
}

float luminance(const std::array<float, 4>& rgba) noexcept
{
    return 0.2126f * rgba[0] + 0.7152f * rgba[1] + 0.0722f * rgba[2];
}

void resetSettings(ImGuiContext*, ImGuiSettingsHandler* handler)
{
    *static_cast<EditorThemeSettings*>(handler->UserData) =
        makeEditorThemePreset(EditorThemePreset::Obsidian);
}

void* openSettings(ImGuiContext*, ImGuiSettingsHandler* handler, const char* name)
{
    return std::strcmp(name, "Appearance") == 0 ? handler->UserData : nullptr;
}

void readSettings(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line)
{
    auto& settings = *static_cast<EditorThemeSettings*>(entry);
    int preset = -1;
    int consumed = 0;
    if (std::sscanf(line, "Preset=%d%n", &preset, &consumed) == 1 &&
        line[consumed] == '\0' &&
        preset >= 0 &&
        preset < static_cast<int>(EditorThemePreset::Count))
    {
        settings = makeEditorThemePreset(static_cast<EditorThemePreset>(preset));
        return;
    }

    unsigned index = 0;
    std::array<float, 4> color{};
    consumed = 0;
    if (std::sscanf(line, "Color%u=%f,%f,%f,%f%n", &index,
                    &color[0], &color[1], &color[2], &color[3], &consumed) != 5 ||
        line[consumed] != '\0' ||
        index >= settings.colors.size())
    {
        return;
    }

    for (float component : color)
    {
        if (!std::isfinite(component) || component < 0.0f || component > 1.0f)
        {
            return;
        }
    }
    settings.colors[index] = color;
}

void applySettings(ImGuiContext*, ImGuiSettingsHandler* handler)
{
    applyEditorThemeColors(*static_cast<EditorThemeSettings*>(handler->UserData));
}

void writeSettings(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* output)
{
    const auto& settings = *static_cast<EditorThemeSettings*>(handler->UserData);
    output->appendf("[%s][Appearance]\nPreset=%d\n",
                    kSettingsType,
                    static_cast<int>(settings.preset));
    for (std::size_t index = 0; index < settings.colors.size(); ++index)
    {
        const auto& color = settings.colors[index];
        output->appendf("Color%u=%.9g,%.9g,%.9g,%.9g\n",
                        static_cast<unsigned>(index),
                        color[0], color[1], color[2], color[3]);
    }
    output->append("\n");
}

} // namespace

EditorThemeSettings makeEditorThemePreset(EditorThemePreset preset)
{
    EditorThemeSettings result;
    result.preset = preset;

    if (preset == EditorThemePreset::Slate)
    {
        result.colors = {{
            {{0.075f, 0.088f, 0.108f, 1.0f}}, // Background / sunken wells
            {{0.108f, 0.125f, 0.152f, 1.0f}}, // Panel surfaces
            {{0.152f, 0.175f, 0.212f, 1.0f}}, // Raised controls
            {{0.195f, 0.224f, 0.270f, 1.0f}}, // Hover
            {{0.178f, 0.205f, 0.248f, 1.0f}}, // Hairline borders
            {{0.310f, 0.560f, 0.880f, 1.0f}}, // Studio steel-blue accent
            {{0.165f, 0.255f, 0.375f, 1.0f}}, // Selection highlight
            {{0.895f, 0.912f, 0.940f, 1.0f}}, // Primary ink
            {{0.540f, 0.580f, 0.645f, 1.0f}}  // Muted labels
        }};
        return result;
    }

    if (preset == EditorThemePreset::Daylight)
    {
        result.colors = {{
            {{0.990f, 0.990f, 0.995f, 1.0f}}, // Crisp white input wells
            {{0.935f, 0.940f, 0.950f, 1.0f}}, // Modern light studio panels
            {{0.882f, 0.890f, 0.908f, 1.0f}}, // Raised controls
            {{0.835f, 0.848f, 0.872f, 1.0f}}, // Hover
            {{0.790f, 0.802f, 0.830f, 1.0f}}, // Subtle hairline borders
            {{0.720f, 0.235f, 0.275f, 1.0f}}, // Rubia madder accent
            {{0.910f, 0.835f, 0.845f, 1.0f}}, // Soft selection tint
            {{0.105f, 0.115f, 0.135f, 1.0f}}, // Crisp dark ink
            {{0.400f, 0.425f, 0.475f, 1.0f}}  // Muted labels
        }};
        return result;
    }

    // Default: Obsidian (Neutral Carbon Studio Dark + Rubia Madder Accent)
    result.preset = EditorThemePreset::Obsidian;
    result.colors = {{
        {{0.082f, 0.088f, 0.100f, 1.0f}}, // Background / sunken wells
        {{0.114f, 0.122f, 0.138f, 1.0f}}, // Panel surfaces
        {{0.158f, 0.168f, 0.190f, 1.0f}}, // Raised controls
        {{0.205f, 0.218f, 0.246f, 1.0f}}, // Hover
        {{0.180f, 0.192f, 0.218f, 1.0f}}, // Subtle hairline borders
        {{0.785f, 0.305f, 0.345f, 1.0f}}, // Rubia madder crimson accent
        {{0.255f, 0.165f, 0.185f, 1.0f}}, // Restrained selection tint
        {{0.905f, 0.912f, 0.925f, 1.0f}}, // Primary ink
        {{0.555f, 0.578f, 0.620f, 1.0f}}  // Muted labels
    }};
    return result;
}

const char* editorThemePresetName(EditorThemePreset preset)
{
    switch (preset)
    {
    case EditorThemePreset::Obsidian: return "Obsidian (Dark)";
    case EditorThemePreset::Slate:    return "Slate (Cool Dark)";
    case EditorThemePreset::Daylight: return "Daylight (Light)";
    default:                          return "Obsidian (Dark)";
    }
}

bool isLightTheme(const EditorThemeSettings& settings) noexcept
{
    return luminance(settings.colors[static_cast<std::size_t>(EditorThemeColor::Panel)]) > 0.5f;
}

EditorThemeSettings* currentEditorThemeSettings()
{
    ImGuiSettingsHandler* handler = ImGui::FindSettingsHandler(kSettingsType);
    return handler ? static_cast<EditorThemeSettings*>(handler->UserData) : nullptr;
}

ImFont* editorFontBold()
{
    return findNamedFont("Rubia Bold");
}

ImFont* editorFontMono()
{
    return findNamedFont("Rubia Mono");
}

void applyEditorTheme(EditorThemeSettings& settings)
{
    settings = makeEditorThemePreset(EditorThemePreset::Obsidian);
    ImGui::StyleColorsDark();

    // Compact, high-density DCC studio geometry (minimal visual noise).
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(6.0f, 6.0f);
    style.FramePadding = ImVec2(6.0f, 2.0f);
    style.ItemSpacing = ImVec2(5.0f, 3.0f);
    style.ItemInnerSpacing = ImVec2(4.0f, 3.0f);
    style.CellPadding = ImVec2(4.0f, 2.0f);
    style.TouchExtraPadding = ImVec2(0.0f, 0.0f);
    style.IndentSpacing = 12.0f;
    style.ScrollbarSize = 9.0f;
    style.GrabMinSize = 8.0f;

    style.WindowRounding = 0.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 2.0f;
    style.TabRounding = 3.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.TabBorderSize = 0.0f;
    style.TabBarBorderSize = 1.0f;
    style.TabBarOverlineSize = 2.0f;
    style.DockingSeparatorSize = 2.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.SeparatorTextPadding = ImVec2(0.0f, 4.0f);

    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    style.WindowMenuButtonPosition = ImGuiDir_None;
    style.TreeLinesFlags = ImGuiTreeNodeFlags_DrawLinesToNodes;
    style.TreeLinesSize = 1.0f;
    style.TreeLinesRounding = 2.0f;

    applyEditorThemeColors(settings);

    ImGuiSettingsHandler handler;
    handler.TypeName = kSettingsType;
    handler.TypeHash = ImHashStr(kSettingsType);
    handler.UserData = &settings;
    handler.ClearAllFn = resetSettings;
    handler.ReadInitFn = resetSettings;
    handler.ReadOpenFn = openSettings;
    handler.ReadLineFn = readSettings;
    handler.ApplyAllFn = applySettings;
    handler.WriteAllFn = writeSettings;
    ImGui::AddSettingsHandler(&handler);
}

void applyEditorThemeColors(const EditorThemeSettings& settings)
{
    const auto getColor = [&](EditorThemeColor role)
    {
        const auto& value = settings.colors[static_cast<std::size_t>(role)];
        return ImVec4(value[0], value[1], value[2], value[3]);
    };

    const bool light = isLightTheme(settings);
    const ImVec4 well = getColor(EditorThemeColor::Background);
    const ImVec4 panel = getColor(EditorThemeColor::Panel);
    const ImVec4 control = getColor(EditorThemeColor::Control);
    const ImVec4 hover = getColor(EditorThemeColor::Hover);
    const ImVec4 border = getColor(EditorThemeColor::Border);
    const ImVec4 accent = getColor(EditorThemeColor::Accent);
    const ImVec4 selection = getColor(EditorThemeColor::Selection);
    const ImVec4 text = getColor(EditorThemeColor::Text);
    const ImVec4 muted = getColor(EditorThemeColor::MutedText);

    const ImVec4 tabStrip = light
        ? ImLerp(panel, border, 0.22f)
        : ImLerp(well, panel, 0.35f);
    const ImVec4 popupBg = light
        ? ImVec4(1.0f, 1.0f, 1.0f, 0.98f)
        : ImLerp(panel, control, 0.25f);
    const ImVec4 headerBg = light
        ? ImLerp(panel, control, 0.55f)
        : ImLerp(panel, control, 0.45f);
    const ImVec4 subtleBorder = ImVec4(border.x, border.y, border.z, light ? 0.85f : 0.70f);
    const ImVec4 treeLine = ImVec4(border.x, border.y, border.z, light ? 0.65f : 0.55f);

    auto& colors = ImGui::GetStyle().Colors;
    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = muted;
    colors[ImGuiCol_WindowBg] = panel;
    colors[ImGuiCol_ChildBg] = well;
    colors[ImGuiCol_PopupBg] = popupBg;
    colors[ImGuiCol_Border] = subtleBorder;
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

    colors[ImGuiCol_FrameBg] = well;
    colors[ImGuiCol_FrameBgHovered] = hover;
    colors[ImGuiCol_FrameBgActive] = selection;

    colors[ImGuiCol_TitleBg] = tabStrip;
    colors[ImGuiCol_TitleBgActive] = tabStrip;
    colors[ImGuiCol_TitleBgCollapsed] = tabStrip;
    colors[ImGuiCol_MenuBarBg] = tabStrip;

    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(muted.x, muted.y, muted.z, 0.35f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(muted.x, muted.y, muted.z, 0.60f);
    colors[ImGuiCol_ScrollbarGrabActive] = accent;

    colors[ImGuiCol_CheckMark] = accent;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = ImLerp(accent, ImVec4(1, 1, 1, 1), 0.18f);

    colors[ImGuiCol_Button] = control;
    colors[ImGuiCol_ButtonHovered] = hover;
    colors[ImGuiCol_ButtonActive] = selection;

    colors[ImGuiCol_Header] = selection;
    colors[ImGuiCol_HeaderHovered] = hover;
    colors[ImGuiCol_HeaderActive] = ImLerp(selection, accent, 0.25f);

    colors[ImGuiCol_Separator] = subtleBorder;
    colors[ImGuiCol_SeparatorHovered] = accent;
    colors[ImGuiCol_SeparatorActive] = accent;

    colors[ImGuiCol_ResizeGrip] = ImVec4(accent.x, accent.y, accent.z, 0.15f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(accent.x, accent.y, accent.z, 0.65f);
    colors[ImGuiCol_ResizeGripActive] = accent;

    colors[ImGuiCol_Tab] = tabStrip;
    colors[ImGuiCol_TabHovered] = hover;
    colors[ImGuiCol_TabSelected] = panel;
    colors[ImGuiCol_TabSelectedOverline] = accent;
    colors[ImGuiCol_TabDimmed] = tabStrip;
    colors[ImGuiCol_TabDimmedSelected] = panel;
    colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(accent.x, accent.y, accent.z, 0.35f);

    colors[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.28f);
    colors[ImGuiCol_DockingEmptyBg] = well;

    colors[ImGuiCol_TableHeaderBg] = headerBg;
    colors[ImGuiCol_TableBorderStrong] = subtleBorder;
    colors[ImGuiCol_TableBorderLight] = ImVec4(border.x, border.y, border.z, 0.35f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_TableRowBgAlt] = light
        ? ImVec4(0.0f, 0.0f, 0.0f, 0.025f)
        : ImVec4(1.0f, 1.0f, 1.0f, 0.022f);

    colors[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.32f);
    colors[ImGuiCol_NavCursor] = accent;
    colors[ImGuiCol_TreeLines] = treeLine;
}

bool editorButton(const char* label, const ImVec2& size, bool primary)
{
    if (ImGui::GetCurrentWindow()->SkipItems)
    {
        return false;
    }

    if (primary)
    {
        const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
        const ImVec4 accentHover = ImLerp(accent, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), 0.12f);
        const ImVec4 accentActive = ImLerp(accent, ImVec4(0.0f, 0.0f, 0.0f, 1.0f), 0.14f);
        ImGui::PushStyleColor(ImGuiCol_Button, accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, accentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.98f, 0.99f, 1.0f));
    }

    const bool clicked = ImGui::Button(label, size);

    if (primary)
    {
        ImGui::PopStyleColor(4);
    }
    else if (ImGui::IsItemVisible())
    {
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const ImU32 edgeColor = ImGui::IsItemHovered()
            ? ImGui::GetColorU32(ImGuiCol_SeparatorHovered, 0.65f)
            : ImGui::GetColorU32(ImGuiCol_Border, 0.80f);
        ImGui::GetWindowDrawList()->AddRect(min, max, edgeColor, ImGui::GetStyle().FrameRounding);
    }

    return clicked;
}

bool beginEditorWindow(const char* title, bool* open, ImGuiWindowFlags flags)
{
    return ImGui::Begin(title, open, flags);
}

bool editorSectionHeader(const char* label, bool defaultOpen)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
    {
        return false;
    }

    const ImGuiID id = window->GetID(label);
    ImGuiStorage* storage = window->DC.StateStorage;
    bool open = storage->GetInt(id, defaultOpen ? 1 : 0) != 0;

    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    const float height = ImGui::GetTextLineHeight() + 6.0f * scale;
    const float availWidth = ImGui::GetContentRegionAvail().x;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImRect rect(pos, ImVec2(pos.x + std::max(availWidth, 1.0f), pos.y + height));

    ImGui::ItemSize(rect);
    if (!ImGui::ItemAdd(rect, id))
    {
        return open;
    }

    bool hovered = false;
    bool held = false;
    if (ImGui::ButtonBehavior(rect, id, &hovered, &held))
    {
        open = !open;
        storage->SetInt(id, open ? 1 : 0);
    }

    ImDrawList* draw = window->DrawList;
    const ImVec4 fillBase = ImGui::GetStyleColorVec4(
        hovered ? ImGuiCol_HeaderHovered : ImGuiCol_TableHeaderBg);
    draw->AddRectFilled(rect.Min, rect.Max, ImGui::GetColorU32(fillBase), 2.0f);

    // Subtle top hairline for clean section rhythm.
    draw->AddLine(
        ImVec2(rect.Min.x, rect.Min.y),
        ImVec2(rect.Max.x, rect.Min.y),
        ImGui::GetColorU32(ImGuiCol_Border, 0.55f),
        1.0f);

    // Crisp vector chevron.
    const float cx = rect.Min.x + 9.0f * scale;
    const float cy = (rect.Min.y + rect.Max.y) * 0.5f;
    const float r = 3.0f * scale;
    const ImU32 chevronColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if (open)
    {
        draw->AddTriangleFilled(
            ImVec2(cx - r, cy - r * 0.55f),
            ImVec2(cx + r, cy - r * 0.55f),
            ImVec2(cx, cy + r * 0.85f),
            chevronColor);
    }
    else
    {
        draw->AddTriangleFilled(
            ImVec2(cx - r * 0.55f, cy - r),
            ImVec2(cx + r * 0.85f, cy),
            ImVec2(cx - r * 0.55f, cy + r),
            chevronColor);
    }

    ImGui::PushFont(editorFontBold(), 0.0f);
    const ImVec2 textPos(rect.Min.x + 18.0f * scale,
                         rect.Min.y + (height - ImGui::GetTextLineHeight()) * 0.5f);
    draw->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), label);
    ImGui::PopFont();

    return open;
}

void editorBadge(const char* text, const ImVec4& tint)
{
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    ImGui::PushFont(editorFontMono(), 0.0f);
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const ImVec2 pad(5.0f * scale, 1.5f * scale);
    const ImVec2 size(textSize.x + pad.x * 2.0f, textSize.y + pad.y * 2.0f);

    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    if (ImGui::IsItemVisible())
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec4 bg(tint.x, tint.y, tint.z, 0.20f);
        const ImVec4 edge(tint.x, tint.y, tint.z, 0.55f);
        draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                            ImGui::GetColorU32(bg), 3.0f);
        draw->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                      ImGui::GetColorU32(edge), 3.0f);
        draw->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y),
                      ImGui::GetColorU32(tint), text);
    }
    ImGui::PopFont();
}

void drawEditorIcon(ImDrawList* drawList, ImVec2 center, float size, EditorIcon icon, ImU32 color)
{
    const float r = size * 0.5f;
    const float t = std::max(1.0f, size * 0.11f);

    switch (icon)
    {
    case EditorIcon::Scene:
    {
        // Isometric hexagon cube outline
        const ImVec2 top(center.x, center.y - r);
        const ImVec2 rt(center.x + r * 0.88f, center.y - r * 0.45f);
        const ImVec2 rb(center.x + r * 0.88f, center.y + r * 0.45f);
        const ImVec2 bot(center.x, center.y + r);
        const ImVec2 lb(center.x - r * 0.88f, center.y + r * 0.45f);
        const ImVec2 lt(center.x - r * 0.88f, center.y - r * 0.45f);
        const ImVec2 pts[6] = {top, rt, rb, bot, lb, lt};
        drawList->AddPolyline(pts, 6, color, ImDrawFlags_Closed, t);
        drawList->AddLine(center, lt, color, t);
        drawList->AddLine(center, rt, color, t);
        drawList->AddLine(center, bot, color, t);
        break;
    }
    case EditorIcon::Node:
    {
        const ImVec2 pts[4] = {
            ImVec2(center.x, center.y - r * 0.85f),
            ImVec2(center.x + r * 0.85f, center.y),
            ImVec2(center.x, center.y + r * 0.85f),
            ImVec2(center.x - r * 0.85f, center.y)};
        drawList->AddPolyline(pts, 4, color, ImDrawFlags_Closed, t);
        break;
    }
    case EditorIcon::Model:
    {
        drawList->AddRect(
            ImVec2(center.x - r * 0.78f, center.y - r * 0.78f),
            ImVec2(center.x + r * 0.78f, center.y + r * 0.78f),
            color, 1.5f, 0, t);
        drawList->AddLine(
            ImVec2(center.x - r * 0.78f, center.y),
            ImVec2(center.x + r * 0.78f, center.y),
            color, t);
        break;
    }
    case EditorIcon::Mesh:
    case EditorIcon::Submesh:
    {
        const ImVec2 a(center.x, center.y - r * 0.85f);
        const ImVec2 b(center.x + r * 0.85f, center.y + r * 0.72f);
        const ImVec2 c(center.x - r * 0.85f, center.y + r * 0.72f);
        if (icon == EditorIcon::Mesh)
        {
            drawList->AddTriangle(a, b, c, color, t);
        }
        else
        {
            drawList->AddTriangleFilled(a, b, c, color);
        }
        break;
    }
    case EditorIcon::Material:
    {
        drawList->AddCircle(center, r * 0.82f, color, 16, t);
        drawList->AddCircleFilled(
            ImVec2(center.x - r * 0.22f, center.y - r * 0.22f),
            r * 0.25f, color, 10);
        break;
    }
    case EditorIcon::Texture:
    {
        const ImVec2 min(center.x - r * 0.80f, center.y - r * 0.80f);
        const ImVec2 max(center.x + r * 0.80f, center.y + r * 0.80f);
        drawList->AddRect(min, max, color, 1.0f, 0, t);
        drawList->AddRectFilled(min, center, color);
        drawList->AddRectFilled(center, max, color);
        break;
    }
    case EditorIcon::Shader:
    {
        const ImVec2 pts[4] = {
            ImVec2(center.x, center.y - r * 0.90f),
            ImVec2(center.x + r * 0.65f, center.y),
            ImVec2(center.x, center.y + r * 0.90f),
            ImVec2(center.x - r * 0.65f, center.y)};
        drawList->AddConvexPolyFilled(pts, 4, color);
        break;
    }
    case EditorIcon::Folder:
    {
        const ImVec2 min(center.x - r * 0.90f, center.y - r * 0.45f);
        const ImVec2 max(center.x + r * 0.90f, center.y + r * 0.75f);
        drawList->AddRectFilled(
            ImVec2(min.x, center.y - r * 0.75f),
            ImVec2(center.x - r * 0.10f, min.y + 1.0f),
            color, 1.0f);
        drawList->AddRect(min, max, color, 1.5f, 0, t);
        break;
    }
    case EditorIcon::File:
    {
        const ImVec2 min(center.x - r * 0.65f, center.y - r * 0.82f);
        const ImVec2 max(center.x + r * 0.65f, center.y + r * 0.82f);
        drawList->AddRect(min, max, color, 1.0f, 0, t);
        drawList->AddLine(
            ImVec2(min.x + r * 0.25f, center.y - r * 0.15f),
            ImVec2(max.x - r * 0.25f, center.y - r * 0.15f),
            color, t);
        drawList->AddLine(
            ImVec2(min.x + r * 0.25f, center.y + r * 0.25f),
            ImVec2(max.x - r * 0.25f, center.y + r * 0.25f),
            color, t);
        break;
    }
    }
}

void editorIconInline(EditorIcon icon, ImU32 color)
{
    const float lineHeight = ImGui::GetTextLineHeight();
    const float iconSize = lineHeight * 0.78f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(iconSize + 2.0f, lineHeight));
    if (ImGui::IsItemVisible())
    {
        const ImU32 resolvedColor =
            color != 0 ? color : ImGui::GetColorU32(ImGuiCol_TextDisabled);
        drawEditorIcon(
            ImGui::GetWindowDrawList(),
            ImVec2(pos.x + iconSize * 0.5f, pos.y + lineHeight * 0.5f),
            iconSize,
            icon,
            resolvedColor);
    }
}

} // namespace rubia::editor
