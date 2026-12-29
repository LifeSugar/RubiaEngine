#pragma once
#include "EditorContext.hpp"
#include "EditorSelection.hpp"
#include "content/EditorImports.hpp"
#include "asset/AssetManager.hpp"
#include "gltf/GLBTypes.hpp"
#include "scene/Scene.hpp"
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <utility>
#include <variant>

namespace rubia::editor
{
// Editor-owned CPU import/scene commands. No Vulkan types; all GPU work uses the frontend port.
class EditorAssetController final
{
public:
    ~EditorAssetController() { stop(); }
    struct FileEntry
    {
        std::filesystem::path path;
        bool directory = false;
    };
    using ImportOptions = editor::ImportOptions;
    // For a scene loader that already owns an isolated CPU registry on its worker.
    static void restoreSource(const EditorContext&, const std::filesystem::path&, ImportOptions);
    void resetDomain(const EditorContext&);
    uint64_t changeRevision() const { return changeRevision_; }
    void updateMaterial(asset::MaterialAssetHandle, asset::MaterialAsset::CreateInfo);
    void prepareMaterials(std::vector<asset::MaterialAssetHandle> handles);
    void browse(std::filesystem::path path, bool includeScenes = false);
    void importFile(std::filesystem::path path, ImportOptions options, bool instantiate = false,
                    uint32_t parent = scene::kInvalidSceneNodeIndex);
    void instantiate(asset::ModelAssetHandle model,
                     uint32_t parent = scene::kInvalidSceneNodeIndex);
    void setPosition(uint32_t node, math::Vec3 position);
    void frameScene();
    std::optional<math::Aabb> takeFocus() { return std::exchange(focus_, {}); }
    void assignMaterial(uint32_t node, asset::MaterialAssetHandle material);
    void buildProgram(asset::ShaderAssetHandle vertex, asset::ShaderAssetHandle fragment);
    void buildTemplate(asset::MaterialTemplateAsset::CreateInfo info);
    void createMaterial(asset::MaterialAsset::CreateInfo info);
    void update(const EditorContext&, EditorSelection&);
    void stop() noexcept;
    [[nodiscard]] const auto& files() const { return files_; }
    [[nodiscard]] const auto& directory() const { return directory_; }
    [[nodiscard]] const auto& message() const { return message_; }
    [[nodiscard]] bool failed() const { return failed_; }
    [[nodiscard]] uint64_t messageRevision() const { return messageRevision_; }
    [[nodiscard]] uint64_t directoryRevision() const { return directoryRevision_; }
    [[nodiscard]] bool browsing() const
    {
        return browseFuture_.valid() || !browseRequested_.empty();
    }
    [[nodiscard]] bool busy() const
    {
        return importFuture_.valid() || !commands_.empty() || !jobs_.empty();
    }
    [[nodiscard]] auto draftProgram() const { return draftProgram_; }
    [[nodiscard]] auto draftTemplate() const { return draftTemplate_; }

private:
    struct Imported
    {
        std::filesystem::path path;
        ImportOptions options;
        std::string key;
        std::vector<std::filesystem::path> externalTextures;
        std::variant<importer::gltf::GLBModel, asset::TextureAsset::CreateInfo,
                     asset::ShaderAsset::CreateInfo>
            data;
        bool instantiate = false;
        uint32_t parent = scene::kInvalidSceneNodeIndex;
    };
    static Imported decode(const std::filesystem::path&, ImportOptions, const std::string&,
                           const ShaderTarget&);
    struct MaterialEdit;
    struct Job
    {
        std::vector<render::ResourceAssetHandle> resources;
        std::vector<asset::MaterialAssetHandle> materials;
        std::vector<render::ResourcePreparationTicket> tickets;
        std::size_t admitted = 0;
        render::PipelinePreparationTicket pipeline;
        std::shared_ptr<MaterialEdit> edit;
        std::function<void(const EditorContext&, EditorSelection&)> publish;
    };
    void enqueueModel(const EditorContext&, asset::ModelAssetHandle, uint32_t);
    void publishImport(const EditorContext&, Imported, EditorSelection&);
    void release(Job&, bool cancel) noexcept;
    std::deque<std::function<void(const EditorContext&, EditorSelection&)>> commands_;
    std::deque<Job> jobs_;
    std::future<Imported> importFuture_;
    std::future<std::pair<std::filesystem::path, std::vector<FileEntry>>> browseFuture_;
    std::filesystem::path browseRequested_;
    bool includeScenes_ = false;
    std::filesystem::path directory_;
    std::vector<FileEntry> files_;
    uint64_t directoryRevision_ = 0;
    std::map<std::string, asset::AnyAssetHandle> imported_;
    asset::AssetDomainId domain_;
    render::ResourcePreparation* preparations_ = nullptr;
    asset::ShaderProgramAssetHandle draftProgram_;
    asset::MaterialTemplateAssetHandle draftTemplate_;
    void notify(std::string message, bool error = false)
    {
        message_ = std::move(message);
        failed_ = error;
        ++messageRevision_;
    }
    std::string message_;
    uint64_t messageRevision_ = 0;
    uint64_t changeRevision_ = 0;
    bool failed_ = false;
    std::optional<math::Aabb> focus_;
};
} // namespace rubia::editor
