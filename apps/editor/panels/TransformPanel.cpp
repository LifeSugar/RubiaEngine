#include "panels/TransformPanel.hpp"

#include "EditorTheme.hpp"
#include "inspectors/InspectorWidgets.hpp"

#include <imgui.h>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>

#include <cmath>

namespace rubia::editor
{
namespace
{

[[nodiscard]] float cleanDisplayValue(float value) noexcept
{
    return std::abs(value) < 0.00005f ? 0.0f : value;
}

void drawVectorRow(const char* label, const glm::vec3& value)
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

void TransformPanel::draw(const glm::mat4& transform, Space space) const
{
    if (!editorSectionHeader("Transform", true))
    {
        return;
    }

    glm::vec3 scale{};
    glm::quat rotation{};
    glm::vec3 translation{};
    glm::vec3 skew{};
    glm::vec4 perspective{};
    if (!glm::decompose(transform, scale, rotation, translation, skew, perspective))
    {
        ImGui::TextDisabled("Transform matrix cannot be decomposed");
        return;
    }

    rotation = glm::normalize(rotation);
    const glm::vec3 rotationDegrees = glm::degrees(glm::eulerAngles(rotation));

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
    if (glm::any(glm::greaterThan(glm::abs(skew), glm::vec3(epsilon))))
    {
        ImGui::TextDisabled("Matrix contains skew; TRS is approximate");
    }
}

} // namespace rubia::editor
