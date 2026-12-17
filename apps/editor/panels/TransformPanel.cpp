#include "panels/TransformPanel.hpp"

#include "EditorTheme.hpp"
#include "inspectors/InspectorWidgets.hpp"

#include <imgui.h>

#include "math/Math.hpp"

#include <cmath>

namespace rubia::editor
{
namespace
{

[[nodiscard]] float cleanDisplayValue(float value) noexcept
{
    return std::abs(value) < 0.00005f ? 0.0f : value;
}

void drawVectorRow(const char* label, const math::Vec3& value)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();

    ImGui::PushFont(editorFontMono(), 0.0f);
    ImGui::TableSetColumnIndex(1);
    ImGui::Text("%.3f", cleanDisplayValue(value.x));
    ImGui::TableSetColumnIndex(2);
    ImGui::Text("%.3f", cleanDisplayValue(value.y));
    ImGui::TableSetColumnIndex(3);
    ImGui::Text("%.3f", cleanDisplayValue(value.z));
    ImGui::PopFont();
}

} // namespace

void TransformPanel::draw(const math::Mat4& transform, Space space) const
{
    if (!editorSectionHeader("Transform", true))
    {
        return;
    }

    math::Vec3 scale{};
    math::Quat rotation{};
    math::Vec3 translation{};
    math::Vec3 skew{};
    math::Vec4 perspective{};
    if (!math::decompose(transform, scale, rotation, translation, skew, perspective))
    {
        ImGui::TextDisabled("Transform matrix cannot be decomposed");
        return;
    }

    rotation = math::normalize(rotation);
    const math::Vec3 rotationDegrees = math::degrees(math::eulerAngles(rotation));

    constexpr ImGuiTableFlags tableFlags =
        ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_SizingStretchSame |
        ImGuiTableFlags_NoSavedSettings;
    if (ImGui::BeginTable("##TransformValues", 4, tableFlags))
    {
        const char* spaceLabel = space == Space::World ? "World" : "Local";
        ImGui::TableSetupColumn(spaceLabel, ImGuiTableColumnFlags_WidthStretch, 1.35f);
        ImGui::TableSetupColumn("X");
        ImGui::TableSetupColumn("Y");
        ImGui::TableSetupColumn("Z");

        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        ImGui::TableSetColumnIndex(0);
        ImGui::TextDisabled("%s", spaceLabel);

        ImGui::PushFont(editorFontBold(), 0.0f);
        ImGui::TableSetColumnIndex(1);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.86f, 0.36f, 0.38f, 1.0f));
        ImGui::TextUnformatted("X");
        ImGui::PopStyleColor();

        ImGui::TableSetColumnIndex(2);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.76f, 0.46f, 1.0f));
        ImGui::TextUnformatted("Y");
        ImGui::PopStyleColor();

        ImGui::TableSetColumnIndex(3);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.38f, 0.62f, 0.90f, 1.0f));
        ImGui::TextUnformatted("Z");
        ImGui::PopStyleColor();
        ImGui::PopFont();

        drawVectorRow("Position", translation);
        drawVectorRow("Rotation", rotationDegrees);
        drawVectorRow("Scale", scale);
        ImGui::EndTable();
    }

    constexpr float epsilon = 0.0001f;
    if (std::abs(skew.x) > epsilon || std::abs(skew.y) > epsilon || std::abs(skew.z) > epsilon)
    {
        ImGui::TextDisabled("Matrix contains skew; TRS is approximate");
    }
}

} // namespace rubia::editor
