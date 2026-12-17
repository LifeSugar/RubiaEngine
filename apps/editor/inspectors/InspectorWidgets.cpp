#include "inspectors/InspectorWidgets.hpp"

#include "EditorTheme.hpp"
#include "asset/TextureAsset.hpp"
#include "render/ApplicationGuiRenderBridge.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstdio>

namespace rubia::editor::widgets
{
namespace
{

thread_local int gPropertyGridDepth = 0;

bool drawAxisDrag(const char* axisLabel,
                  const ImVec4& axisColor,
                  float& component,
                  float speed,
                  float resetValue,
                  float width)
{
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
    const float badgeWidth = 15.0f * scale;
    const float frameHeight = ImGui::GetFrameHeight();
    bool changed = false;

    ImGui::PushID(axisLabel);

    // Compact colored left-edge axis reset pill
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(axisColor.x, axisColor.y, axisColor.z, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, axisColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImLerp(axisColor, ImVec4(1, 1, 1, 1), 0.15f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.98f, 0.99f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
    ImGui::PushFont(editorFontBold(), 0.0f);
    if (ImGui::Button(axisLabel, ImVec2(badgeWidth, frameHeight)))
    {
        component = resetValue;
        changed = true;
    }
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);

    ImGui::SameLine(0.0f, 1.0f);
    ImGui::SetNextItemWidth(std::max(28.0f * scale, width - badgeWidth - 1.0f));
    ImGui::PushFont(editorFontMono(), 0.0f);
    changed |= ImGui::DragFloat("##V", &component, speed, 0.0f, 0.0f, "%.3f");
    ImGui::PopFont();

    ImGui::PopID();
    return changed;
}

} // namespace

const char* displayName(const std::string& name, const char* fallback) noexcept
{
    return name.empty() ? fallback : name.c_str();
}

bool drawInspectorHeader(const char* typeBadge,
                         const ImVec4& badgeTint,
                         const char* title,
                         bool canGoBack)
{
    bool backClicked = false;
    if (canGoBack)
    {
        if (editorButton("<", ImVec2(20.0f * std::max(1.0f, ImGui::GetStyle().FontScaleDpi), 0.0f)))
        {
            backClicked = true;
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Back to previous selection");
        }
        ImGui::SameLine();
    }

    editorBadge(typeBadge, badgeTint);
    ImGui::SameLine();

    ImGui::PushFont(editorFontBold(), 0.0f);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();

    ImGui::Separator();
    return backClicked;
}

bool beginPropertyGrid(const char* id, float labelFraction)
{
    constexpr ImGuiTableFlags flags =
        ImGuiTableFlags_SizingStretchProp |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_NoSavedSettings |
        ImGuiTableFlags_PadOuterX;

    if (!ImGui::BeginTable(id, 2, flags))
    {
        return false;
    }

    const float clamped = std::clamp(labelFraction, 0.20f, 0.65f);
    ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthStretch, clamped);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f - clamped);
    ++gPropertyGridDepth;
    return true;
}

void endPropertyGrid()
{
    if (gPropertyGridDepth > 0)
    {
        --gPropertyGridDepth;
        ImGui::EndTable();
    }
}

bool beginPropertyRow(const char* label, bool framed)
{
    ImGui::PushID(label);
    if (gPropertyGridDepth == 0)
    {
        if (!ImGui::BeginTable("##Property", 2,
                               ImGuiTableFlags_SizingStretchProp |
                                   ImGuiTableFlags_NoSavedSettings))
        {
            ImGui::PopID();
            return false;
        }
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthStretch, 0.37f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.63f);
    }

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (framed)
    {
        ImGui::AlignTextToFramePadding();
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();

    ImGui::TableNextColumn();
    if (framed)
    {
        ImGui::SetNextItemWidth(-1.0f);
    }
    return true;
}

void endPropertyRow()
{
    if (gPropertyGridDepth == 0)
    {
        ImGui::EndTable();
    }
    ImGui::PopID();
}

void drawProperty(const char* label, const char* value)
{
    if (beginPropertyRow(label))
    {
        ImGui::TextWrapped("%s", value);
        endPropertyRow();
    }
}

void drawMonoProperty(const char* label, const char* value)
{
    if (beginPropertyRow(label))
    {
        ImGui::PushFont(editorFontMono(), 0.0f);
        ImGui::TextWrapped("%s", value);
        ImGui::PopFont();
        endPropertyRow();
    }
}

void drawProperty(const char* label, uint32_t value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%u", value);
    drawMonoProperty(label, text);
}

void drawProperty(const char* label, float value)
{
    char text[64];
    std::snprintf(text, sizeof(text), "%.3f", value);
    drawMonoProperty(label, text);
}

bool drawReference(const char* label, const char* value, int id)
{
    ImGui::PushID(id);
    bool clicked = false;
    if (beginPropertyRow(label, true))
    {
        const float avail = ImGui::GetContentRegionAvail().x;
        const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);
        const float jumpWidth = 22.0f * scale;
        const float textWidth = std::max(24.0f, avail - jumpWidth - 3.0f);

        // Single-row compact clickable asset reference chip
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
        clicked |= editorButton(value, ImVec2(textWidth, 0.0f));
        ImGui::PopStyleVar();

        ImGui::SameLine(0.0f, 3.0f);
        clicked |= editorButton(">", ImVec2(jumpWidth, 0.0f));
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Inspect %s", value);
        }
        endPropertyRow();
    }
    ImGui::PopID();
    return clicked;
}

bool drawVec3Control(const char* label, math::Vec3& value, float speed, float resetValue)
{
    bool changed = false;
    if (beginPropertyRow(label, true))
    {
        const float spacing = 4.0f;
        const float avail = ImGui::GetContentRegionAvail().x;
        const float itemWidth = (avail - spacing * 2.0f) / 3.0f;

        changed |= drawAxisDrag("X", ImVec4(0.76f, 0.25f, 0.27f, 1.0f), value.x, speed, resetValue, itemWidth);
        ImGui::SameLine(0.0f, spacing);
        changed |= drawAxisDrag("Y", ImVec4(0.28f, 0.62f, 0.34f, 1.0f), value.y, speed, resetValue, itemWidth);
        ImGui::SameLine(0.0f, spacing);
        changed |= drawAxisDrag("Z", ImVec4(0.26f, 0.49f, 0.78f, 1.0f), value.z, speed, resetValue, itemWidth);

        endPropertyRow();
    }
    return changed;
}

void drawTextureImage(render::ApplicationGuiRenderBridge& texturePreviews,
                      asset::TextureAssetHandle handle,
                      const asset::TextureAsset& texture,
                      float maxWidth,
                      float maxHeight)
{
    if (texture.width() == 0 || texture.height() == 0 || maxWidth <= 0.0f || maxHeight <= 0.0f)
    {
        ImGui::TextDisabled("Preview unavailable");
        return;
    }

    const render::ApplicationGuiTexture preview = texturePreviews.preview(handle);
    if (!preview)
    {
        ImGui::TextDisabled("Preview unavailable");
        return;
    }

    const float aspect =
        static_cast<float>(texture.width()) / static_cast<float>(texture.height());
    ImVec2 size{maxWidth, maxWidth / aspect};
    if (size.y > maxHeight)
    {
        size.y = maxHeight;
        size.x = maxHeight * aspect;
    }

    const ImTextureRef textureReference(static_cast<ImTextureID>(preview.textureId));
    ImGui::ImageWithBg(
        textureReference,
        size,
        ImVec2(0.0f, 0.0f),
        ImVec2(1.0f, 1.0f),
        ImVec4(0.11f, 0.12f, 0.14f, 1.0f));
    if (ImGui::IsItemVisible())
    {
        ImGui::GetWindowDrawList()->AddRect(
            ImGui::GetItemRectMin(),
            ImGui::GetItemRectMax(),
            ImGui::GetColorU32(ImGuiCol_Border),
            2.0f);
    }
}

} // namespace rubia::editor::widgets
