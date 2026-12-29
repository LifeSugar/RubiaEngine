#pragma once

#include "OrbitCamera.hpp"
#include "content/DemoContent.hpp"
#include "content/EditorAssetController.hpp"

#include "content/TextureReimportQueue.hpp"
#include <QTemporaryDir>
#include <QObject>
#include <QRectF>
#include <QUndoStack>
#include <future>

namespace rubia::editor::qt
{
namespace fs = std::filesystem;
inline QString text(const std::string& utf8)
{
    return QString::fromStdString(utf8);
}
inline QString displayPath(const fs::path& path)
{
    return text(path.u8string());
}
inline fs::path filePath(const QString& name)
{
    return fs::u8path(name.toStdString());
}

/// Shared, CPU-owned data. Bootstrapping happens in an isolated asset domain on
/// a worker. Only the event thread observes the result and edits the scene.
struct Content
{
    asset::AssetManager assets;
    DemoContent defaults;
    asset::MeshAssetHandle grid;
    asset::MaterialAssetHandle gridMaterial;
    QString gridError;
    asset::ModelAssetHandle cube;
    std::unique_ptr<QTemporaryDir> cache;
    EditorImports imports;
};

asset::ModelAssetHandle makeCube(Content& content);

struct SceneDocument
{
    Content content;
    scene::Scene scene{{"Untitled Scene", {}}};
    math::Vec3 pivot{0.0f};
    float distance = 6, yaw = 32, pitch = -23;
    bool grid = true;
};

class Workspace final : public QObject
{
    Q_OBJECT
public:
    static fs::path assetDirectory();
    explicit Workspace(bool shaded, const fs::path& root = assetDirectory(),
                       const fs::path& startupFile = {});
    void advance(render::ResourcePreparation* preparation, bool cpuOnly);
    void stop(render::ResourcePreparation* preparation);
    bool busy() const { return loading() || controller.busy() || reimports_.busy(); }
    bool modified() const { return changed_ || !undo.isClean(); }
    const fs::path& scenePath() const { return path_; }
    bool saveScene(const fs::path& path);
    bool openScene(const fs::path& path);
    bool newScene() { return openScene({}); }
    bool reimport(asset::TextureAssetHandle, importer::texture::TextureImportSettings);
    void reimportTextures(asset::MaterialAssetHandle);
    void select(InspectorTarget target, bool follow = false);
    QRectF selectionRect(QSize viewport) const;
    void back();
    void frame();
    void import(const fs::path& path, uint32_t parent = scene::kInvalidSceneNodeIndex,
                EditorAssetController::ImportOptions options = {});
    void transform(uint32_t index, const math::Mat4& matrix);
    void setVisible(uint32_t index, bool visible);
    void addCube();
    void report(const QString& message, bool error = false);
    bool loaded() const { return bool(content.defaults.defaultMaterial); }
    bool loading() const { return loading_.valid(); }

    Content content;
    scene::Scene scene;
    EditorSelection selection;
    EditorAssetController controller;
    OrbitCamera view;
    QUndoStack undo;
    bool showGrid = true;

Q_SIGNALS:
    void documentReset();
    void documentChanged();
    void contentsChanged();
    void hierarchyChanged();
    void selectionChanged();
    void directoryChanged();
    void nodeChanged(uint32_t index);
    void viewChanged();
    void logged(const QString& message, bool error);

private:
    void beginLoad(const fs::path& path);
    EditorContext context(render::ResourcePreparation*, bool cpuOnly);
    TextureReimportQueue reimports_;
    fs::path root_, path_, requested_;
    bool shaded_, changed_ = false;
    std::future<SceneDocument> loading_;
};
} // namespace rubia::editor::qt
