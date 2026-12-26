#include "panels/AssetBrowserPanel.hpp"
#include "panels/DragPayloads.hpp"

#include "EditorTheme.hpp"
#include "asset/AssetManager.hpp"
#include "inspectors/InspectorWidgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace rubia::editor
{
namespace
{

struct GlobalTextureReimportBatch
{
    std::vector<importer::texture::TextureReimportRequest> requests;
    bool busy = false;
};

[[nodiscard]] GlobalTextureReimportBatch collectTextureReimports(
    const asset::AssetManager& assets,
    const importer::texture::TextureImportRegistry* textureImports)
{
    GlobalTextureReimportBatch result{};
    if (textureImports == nullptr)
    {
        return result;
    }

    for (asset::TextureAssetHandle texture : assets.textureHandles())
    {
        const importer::texture::TextureImportRecord* record = textureImports->find(texture);
        if (record == nullptr)
        {
            continue;
        }
        result.busy = result.busy || record->reimporting;
        result.requests.push_back({texture, record->settings});
    }
    return result;
}

template <typename Handle>
[[nodiscard]] bool isSelected(const EditorSelection& selection, Handle handle) noexcept
{
    const Handle* selected = std::get_if<Handle>(&selection.target());
    return selected != nullptr && *selected == handle;
}

template <typename Handle>
void pushHandleId(Handle handle)
{
    ImGui::PushID(static_cast<int>(handle.index));
    ImGui::PushID(static_cast<int>(handle.generation));
}

void popHandleId()
{
    ImGui::PopID();
    ImGui::PopID();
}

bool drawIconSelectable(const char* label, bool selected, EditorIcon icon, ImU32 iconColor,
                        ImGuiSelectableFlags flags = 0)
{
    const float iconSize = ImGui::GetTextLineHeight() * 0.70f;
    std::string padded = "     ";
    padded += label;

    const bool clicked = ImGui::Selectable(padded.c_str(), selected, flags);
    if (ImGui::IsItemVisible())
    {
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        drawEditorIcon(
            ImGui::GetWindowDrawList(),
            ImVec2(min.x + iconSize * 0.50f + 3.0f, (min.y + max.y) * 0.5f),
            iconSize,
            icon,
            iconColor);
        if (selected)
        {
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(min.x, min.y + 1.0f),
                ImVec2(min.x + 2.0f, max.y - 1.0f),
                ImGui::GetColorU32(ImGuiCol_CheckMark));
        }
    }
    return clicked;
}

} // namespace

std::vector<importer::texture::TextureReimportRequest> AssetBrowserPanel::draw(
    const asset::AssetManager& assets,
    const importer::texture::TextureImportRegistry* textureImports,
    EditorSelection& selection,
    bool* open,
    EditorAssetController* controller)
{
    std::vector<importer::texture::TextureReimportRequest> reimports;
    const bool visible = beginEditorWindow("Assets", open);
    if (!visible)
    {
        ImGui::End();
        return reimports;
    }

    if (!ImGui::BeginTabBar("##AssetsModeTabs", ImGuiTabBarFlags_None))
    {
        ImGui::End();
        return reimports;
    }

    // Tab 1: Loaded project assets (compact 3-column grid + shaders)
    if (ImGui::BeginTabItem("Project"))
    {
        const GlobalTextureReimportBatch batch = collectTextureReimports(assets, textureImports);
        const std::string reimportLabel =
            "Reimport Textures (" + std::to_string(batch.requests.size()) + ")";
        const float buttonWidth =
            ImGui::CalcTextSize(reimportLabel.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        const float avail = ImGui::GetContentRegionAvail().x;
        const bool sameRow = avail > buttonWidth + 140.0f;

        ImGui::SetNextItemWidth(sameRow ? avail - buttonWidth - 5.0f : -1.0f);
        ImGui::InputTextWithHint("##AssetSearch", "Search loaded assets...", search_.data(), search_.size());
        const ImGuiTextFilter filter(search_.data());

        if (sameRow)
        {
            ImGui::SameLine(0.0f, 5.0f);
        }

        const bool reimportDisabled = batch.requests.empty() || batch.busy;
        ImGui::BeginDisabled(reimportDisabled);
        if (editorButton(reimportLabel.c_str()))
        {
            reimports = batch.requests;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            if (batch.requests.empty())
            {
                ImGui::SetTooltip("No source-backed textures are registered");
            }
            else if (batch.busy)
            {
                ImGui::SetTooltip("Texture reimport is already running");
            }
            else
            {
                ImGui::SetTooltip("Cook and replace every registered texture sequentially");
            }
        }

        ImGui::Separator();

        const int columns = ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 38.0f ? 3 : 1;
        const float colHeight = columns > 1 ? std::max(60.0f, ImGui::GetContentRegionAvail().y) : 0.0f;
        if (ImGui::BeginTable("##AssetCategories", columns,
                              ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV))
        {
            // Column 1: Models
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            if (ImGui::BeginChild("##ModelsCol", ImVec2(0.0f, colHeight)))
            {
                const std::vector<asset::ModelAssetHandle> models = assets.modelHandles();
                const std::string modelHeader = "Models (" + std::to_string(models.size()) + ")";
                if (editorSectionHeader(modelHeader.c_str(), true))
                {
                    ImGui::PushID("Models");
                    for (asset::ModelAssetHandle handle : models)
                    {
                        const asset::ModelAsset& model = assets.model(handle);
                        const char* name = widgets::displayName(model.name(), "Unnamed Model");
                        if (!filter.PassFilter(name))
                        {
                            continue;
                        }
                        pushHandleId(handle);
                        if (drawIconSelectable(name, isSelected(selection, handle),
                                               EditorIcon::Model, IM_COL32(154, 186, 224, 220)))
                        {
                            selection.select(InspectorTarget{handle});
                        }
                        if (ImGui::BeginDragDropSource())
                        {
                            ImGui::SetDragDropPayload(ModelPayload, &handle, sizeof(handle));
                            ImGui::TextUnformatted(name);
                            ImGui::EndDragDropSource();
                        }
                        popHandleId();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();

            // Column 2: Materials
            ImGui::TableNextColumn();
            if (ImGui::BeginChild("##MaterialsCol", ImVec2(0.0f, colHeight)))
            {
                const std::vector<asset::MaterialAssetHandle> materials = assets.materialHandles();
                const std::string materialHeader = "Materials (" + std::to_string(materials.size()) + ")";
                if (editorSectionHeader(materialHeader.c_str(), true))
                {
                    ImGui::PushID("Materials");
                    for (asset::MaterialAssetHandle handle : materials)
                    {
                        const asset::MaterialAsset& material = assets.material(handle);
                        const char* name = widgets::displayName(material.name(), "Unnamed Material");
                        if (!filter.PassFilter(name))
                        {
                            continue;
                        }
                        pushHandleId(handle);
                        if (drawIconSelectable(name, isSelected(selection, handle),
                                               EditorIcon::Material, IM_COL32(218, 128, 134, 230)))
                        {
                            selection.select(InspectorTarget{handle});
                        }
                        if (ImGui::BeginDragDropSource())
                        {
                            ImGui::SetDragDropPayload(MaterialPayload, &handle, sizeof(handle));
                            ImGui::TextUnformatted(name);
                            ImGui::EndDragDropSource();
                        }
                        popHandleId();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();

            // Column 3: Textures + Shaders
            ImGui::TableNextColumn();
            if (ImGui::BeginChild("##TexturesCol", ImVec2(0.0f, colHeight)))
            {
                const std::vector<asset::TextureAssetHandle> textures = assets.textureHandles();
                const std::string textureHeader = "Textures (" + std::to_string(textures.size()) + ")";
                if (editorSectionHeader(textureHeader.c_str(), true))
                {
                    ImGui::PushID("Textures");
                    for (asset::TextureAssetHandle handle : textures)
                    {
                        const asset::TextureAsset& texture = assets.texture(handle);
                        const char* name = widgets::displayName(texture.name(), "Unnamed Texture");
                        if (!filter.PassFilter(name))
                        {
                            continue;
                        }
                        pushHandleId(handle);
                        if (drawIconSelectable(name, isSelected(selection, handle),
                                               EditorIcon::Texture, IM_COL32(138, 198, 162, 220)))
                        {
                            selection.select(InspectorTarget{handle});
                        }
                        if (ImGui::BeginDragDropSource())
                        {
                            ImGui::SetDragDropPayload(TexturePayload, &handle, sizeof(handle));
                            ImGui::TextUnformatted(name);
                            ImGui::EndDragDropSource();
                        }
                        if (textureImports != nullptr)
                        {
                            const importer::texture::TextureImportRecord* record =
                                textureImports->find(handle);
                            if (record != nullptr && ImGui::IsItemHovered())
                            {
                                ImGui::SetTooltip(
                                    "%s\n%s",
                                    record->sourcePath.string().c_str(),
                                    record->reimporting ? "Reimporting" : "Source-backed");
                            }
                        }
                        popHandleId();
                    }
                    ImGui::PopID();
                }

                const auto shaders = assets.shaderHandles();
                if (!shaders.empty())
                {
                    const std::string shaderHeader = "Shaders (" + std::to_string(shaders.size()) + ")";
                    if (editorSectionHeader(shaderHeader.c_str(), false))
                    {
                        ImGui::PushFont(editorFontMono(), 0.0f);
                        for (auto handle : shaders)
                        {
                            const auto& shader = assets.shader(handle);
                            if (!filter.PassFilter(shader.name().c_str()))
                            {
                                continue;
                            }
                            editorIconInline(EditorIcon::Shader, IM_COL32(218, 184, 110, 220));
                            ImGui::SameLine(0.0f, 3.0f);
                            ImGui::Text("%s  [%s:%s]",
                                        shader.name().c_str(),
                                        shader.stage() == asset::ShaderStage::Vertex ? "VS" : "PS",
                                        shader.entryPoint().c_str());
                        }
                        ImGui::PopFont();
                    }
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();

            ImGui::EndTable();
        }
        ImGui::EndTabItem();
    }

    // Tab 2: Disk Browser / File Import
    if (controller && ImGui::BeginTabItem("Import"))
    {
        drawFiles(assets, *controller);
        ImGui::EndTabItem();
    }

    // Tab 3: Material Authoring
    if (controller && ImGui::BeginTabItem("Create Material"))
    {
        materialAuthoring_.draw(assets, *controller);
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
    ImGui::End();
    return reimports;
}

void AssetBrowserPanel::drawFiles(const asset::AssetManager&, EditorAssetController& controller)
{
    const float scale = std::max(1.0f, ImGui::GetStyle().FontScaleDpi);

    // Row 1: Compact path navigation bar
    const float buttonsWidth = 148.0f * scale;
    ImGui::SetNextItemWidth(std::max(120.0f, ImGui::GetContentRegionAvail().x - buttonsWidth));
    ImGui::PushFont(editorFontMono(), 0.0f);
    ImGui::InputTextWithHint("##Directory", "Directory path...", directory_.data(), directory_.size());
    ImGui::PopFont();
    ImGui::SameLine(0.0f, 4.0f);
    if (editorButton("Open"))
    {
        controller.browse(std::filesystem::u8path(directory_.data()));
    }
    ImGui::SameLine(0.0f, 3.0f);
    if (editorButton("Up") && !controller.directory().empty())
    {
        controller.browse(controller.directory().parent_path());
    }
    ImGui::SameLine(0.0f, 3.0f);
    if (editorButton("Refresh") && !controller.directory().empty())
    {
        controller.browse(controller.directory());
    }

    // Row 2: Compact inline import options strip
    ImGui::SetNextItemWidth(92.0f * scale);
    ImGui::Combo("##ShaderStage", &shaderStage_, "Vertex (VS)\0Pixel (PS)\0");
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::SetNextItemWidth(110.0f * scale);
    ImGui::PushFont(editorFontMono(), 0.0f);
    ImGui::InputTextWithHint("##EntryPoint", "Entry point", entryPoint_.data(), entryPoint_.size());
    ImGui::PopFont();
    ImGui::SameLine(0.0f, 8.0f);
    ImGui::Checkbox("sRGB", &srgb_);
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Texture sRGB transfer (disable for normal/ORM/data maps)");
    }

    ImGui::SameLine(0.0f, 10.0f);
    ImGui::PushFont(editorFontMono(), 0.0f);
    ImGui::TextDisabled("%s", controller.directory().string().c_str());
    ImGui::PopFont();

    if (!controller.message().empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
        ImGui::TextUnformatted(controller.message().c_str());
        ImGui::PopStyleColor();
    }

    ImGui::Separator();

    // Full-height file list well
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
    if (ImGui::BeginChild("##SourceFiles", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding))
    {
        for (const auto& entry : controller.files())
        {
            const auto path = entry.path.u8string();
            const std::string utf8(reinterpret_cast<const char*>(path.data()), path.size());
            const auto filename = entry.path.filename().u8string();
            std::string label(reinterpret_cast<const char*>(filename.data()), filename.size());
            if (entry.path.extension() == ".spv")
            {
                label = "[SPIR-V] " + label;
            }

            ImGui::PushID(utf8.c_str());
            const EditorIcon icon = entry.directory ? EditorIcon::Folder : EditorIcon::File;
            const ImU32 color = entry.directory
                ? IM_COL32(218, 184, 106, 225)
                : IM_COL32(162, 172, 188, 210);

            if (drawIconSelectable(label.c_str(), false, icon, color,
                                   ImGuiSelectableFlags_AllowDoubleClick) &&
                ImGui::IsMouseDoubleClicked(0))
            {
                if (entry.directory)
                {
                    controller.browse(entry.path);
                }
                else
                {
                    EditorAssetController::ImportOptions options;
                    options.stage = shaderStage_ == 0
                        ? asset::ShaderStage::Vertex
                        : asset::ShaderStage::Fragment;
                    options.entryPoint = entryPoint_.data();
                    options.colorSpace = srgb_
                        ? asset::TextureColorSpace::Srgb
                        : asset::TextureColorSpace::Linear;
                    controller.importFile(entry.path, options);
                }
            }

            auto ext = entry.path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!entry.directory && (ext == ".glb" || ext == ".gltf") && ImGui::BeginDragDropSource())
            {
                ImGui::SetDragDropPayload(ModelFilePayload, utf8.c_str(), utf8.size() + 1);
                ImGui::TextUnformatted(label.c_str());
                ImGui::EndDragDropSource();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

} // namespace rubia::editor
