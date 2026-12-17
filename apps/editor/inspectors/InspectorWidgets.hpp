#pragma once

#include "EditorFwd.hpp"
#include "asset/AssetFwd.hpp"
#include "math/Vec3.hpp"

#include <imgui.h>

#include <cstdint>
#include <string>

namespace rubia::editor::widgets
{

[[nodiscard]] const char* displayName(
    const std::string& name,
    const char* fallback) noexcept;

/// Compact single-line header banner for an Inspector target (badge + bold title + optional back).
/// Returns true if the back button was clicked.
bool drawInspectorHeader(const char* typeBadge,
                         const ImVec4& badgeTint,
                         const char* title,
                         bool canGoBack);

/// Opens a shared 2-column compact property grid so consecutive property rows
/// align perfectly inside one table instead of creating per-row tables.
[[nodiscard]] bool beginPropertyGrid(const char* id, float labelFraction = 0.37f);
void endPropertyGrid();

/// End a row only when beginPropertyRow returns true. Works both inside a
/// beginPropertyGrid/endPropertyGrid scope and standalone.
[[nodiscard]] bool beginPropertyRow(const char* label, bool framed = false);
void endPropertyRow();

void drawProperty(const char* label, const char* value);
void drawProperty(const char* label, uint32_t value);
void drawProperty(const char* label, float value);
void drawMonoProperty(const char* label, const char* value);

/// Compact single-row asset reference with an inline clickable jump chip.
[[nodiscard]] bool drawReference(
    const char* label,
    const char* value,
    int id);

/// Blender/Unreal-style inline Vec3 drag control with R/G/B axis badges.
/// Clicking an axis badge resets that component to resetValue.
bool drawVec3Control(const char* label,
                     math::Vec3& value,
                     float speed = 0.01f,
                     float resetValue = 0.0f);

void drawTextureImage(
    render::ApplicationGuiRenderBridge& texturePreviews,
    asset::TextureAssetHandle handle,
    const asset::TextureAsset& texture,
    float maxWidth,
    float maxHeight);

} // namespace rubia::editor::widgets
