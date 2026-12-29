#include "Workspace.hpp"
#include "SceneFile.hpp"
#include "shader/SlangShaderCompiler.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <chrono>

namespace rubia::editor::qt
{
namespace
{
constexpr auto kVulkanProfile = "spirv_1_3";

void makeGrid(Content& content, const fs::path& path)
{
    using namespace asset;
    auto& assets = content.assets;
    const auto compile = [&](ShaderStage stage, const char* entry)
    {
        return assets.createShader(importer::shader::SlangShaderCompiler{}.compile(
            path, stage, entry, {ShaderBackend::Vulkan, kVulkanProfile}));
    };
    MaterialTemplateAsset::CreateInfo info;
    info.name = "Editor grid";
    info.program = assets.createShaderProgram(
        {"Editor grid",
         {compile(ShaderStage::Vertex, "VSMain"), compile(ShaderStage::Fragment, "PSMain")}});
    MaterialAsset::CreateInfo material;
    material.name = info.name;
    material.materialTemplate = assets.createMaterialTemplate(std::move(info));
    material.parameters = {{"background", math::Vec4(0.026f, 0.031f, 0.042f, 1.0f)}};
    material.renderState.doubleSided = true;
    material.renderState.depth.writeEnabled = false;
    content.gridMaterial = assets.createMaterial(std::move(material));

    MeshAsset::CreateInfo grid;
    grid.name = "Editor backdrop";
    grid.vertices = {{{-1, -1, 0}}, {{3, -1, 0}}, {{-1, 3, 0}}};
    grid.submeshes.push_back({0, 3, 0, 0, content.gridMaterial});
    content.grid = assets.createMesh(std::move(grid));
}

} // namespace

asset::ModelAssetHandle makeCube(Content& content)
{
    using namespace math;
    asset::MeshAsset::CreateInfo mesh;
    mesh.name = "Cube";
    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int axis = 0; axis < 3; ++axis)
        for (float sign : {-1.0f, 1.0f})
        {
            const auto n = axes[axis] * sign;
            const auto u = axes[(axis + 1) % 3];
            const auto v = cross(n, u);
            const auto base = uint32_t(mesh.vertices.size());
            for (const Vec2 uv : {Vec2{0, 0}, Vec2{1, 0}, Vec2{1, 1}, Vec2{0, 1}})
                mesh.vertices.push_back(
                    {n * 0.5f + u * (uv.x - 0.5f) + v * (uv.y - 0.5f), n, uv, Vec4(u, 1.0f)});
            mesh.indices.insert(mesh.indices.end(),
                                {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    mesh.submeshes.push_back({0, 24, 0, 36, content.defaults.defaultMaterial});
    asset::ModelNode node;
    node.name = "Cube";
    node.meshes.push_back(content.assets.createMesh(std::move(mesh)));
    return content.assets.createModel({"Cube", {std::move(node)}});
}

namespace
{
class NodeEdit final : public QUndoCommand
{
public:
    using Edit = std::function<void(scene::Scene&)>;
    NodeEdit(const QString& name, Workspace& workspace, uint32_t index, Edit apply, Edit revert)
        : QUndoCommand(name), workspace_(workspace), index_(index), apply_(std::move(apply)),
          revert_(std::move(revert))
    {
    }
    void redo() override { change(apply_); }
    void undo() override { change(revert_); }

private:
    void change(const Edit& edit)
    {
        edit(workspace_.scene);
        Q_EMIT workspace_.nodeChanged(index_);
        Q_EMIT workspace_.viewChanged();
    }
    Workspace& workspace_;
    uint32_t index_;
    Edit apply_;
    Edit revert_;
};
} // namespace

fs::path Workspace::assetDirectory()
{
    const auto dir = filePath(QCoreApplication::applicationDirPath());
    const auto source = fs::u8path(RUBIA_SOURCE_ASSETS);
    std::error_code ec;
#ifdef Q_OS_MACOS
    const auto packaged = (dir / "../Resources/Assets").lexically_normal();
    if (fs::is_directory(packaged, ec) && QDir::current().isRoot())
        return packaged;
#else
    const auto packaged = dir / "Assets";
#endif
    return fs::is_directory(source, ec) ? source : packaged;
}

Workspace::Workspace(bool shaded, const fs::path& root, const fs::path& startupFile)
    : root_(root), shaded_(shaded)
{
    scene.create({"Untitled Scene", {}});
    connect(&undo, &QUndoStack::cleanChanged, this, &Workspace::documentChanged);
    controller.browse(root, true);
    beginLoad(startupFile);
}

void Workspace::beginLoad(const fs::path& path)
{
    requested_ = path;
    loading_ = std::async(std::launch::async,
                          [root = root_, shaded = shaded_, path]
                          {
                              DemoContentLoader::CreateInfo info;
                              info.cookedAssetDirectory = root;
                              info.pbrVertexShader = "shaders/triangle.vert.hlsl";
                              info.pbrFragmentShader = "shaders/editor_preview.frag.hlsl";
                              info.presentVertexShader = "shaders/present.vert.hlsl";
                              info.presentFragmentShader = "shaders/present.frag.hlsl";
                              info.shaderTarget = {ShaderBackend::Vulkan, kVulkanProfile};
                              SceneDocument doc;
                              auto& result = doc.content;
                              result.cache = std::make_unique<QTemporaryDir>();
                              if (!result.cache->isValid())
                                  throw std::runtime_error("Cannot create texture cache");
                              result.imports.cacheDirectory = filePath(result.cache->path());
                              result.defaults =
                                  DemoContentLoader::loadBuiltins(result.assets, info);
                              if (shaded)
                              {
                                  try
                                  {
                                      makeGrid(result, root / "shaders/editor_grid.hlsl");
                                  }
                                  catch (const std::exception& error)
                                  {
                                      // The CPU viewport still works with the default material.
                                      result.gridError = text(error.what());
                                  }
                              }
                              if (!path.empty())
                                  readScene(doc, path, info.shaderTarget);
                              return doc;
                          });
}

bool Workspace::openScene(const fs::path& path)
{
    if (busy())
    {
        report(tr("Wait for the current import or load to finish."), true);
        return false;
    }
    beginLoad(path);
    Q_EMIT documentChanged();
    report(path.empty() ? tr("Creating scene…") : tr("Opening %1…").arg(displayPath(path)));
    return true;
}

bool Workspace::saveScene(const fs::path& path)
{
    if (!loaded() || busy() || path.empty())
    {
        report(tr("Finish loading and importing before saving."), true);
        return false;
    }
    try
    {
        writeScene(*this, path);
        path_ = path;
        changed_ = false;
        undo.setClean();
        Q_EMIT documentChanged();
        report(tr("Saved %1").arg(displayPath(path)));
        return true;
    }
    catch (const std::exception& error)
    {
        report(tr("Save failed. %1").arg(text(error.what())), true);
        return false;
    }
}

bool Workspace::reimport(asset::TextureAssetHandle texture,
                         importer::texture::TextureImportSettings settings)
{
    if (loading() || !content.imports.textures.contains(texture) ||
        !reimports_.enqueue({texture, std::move(settings)}))
        return false;
    report(tr("Reimporting %1…").arg(text(content.assets.texture(texture).name())));
    return true;
}

void Workspace::reimportTextures(asset::MaterialAssetHandle material)
{
    int count = 0;
    for (auto handle : content.assets.material(material).textures())
        if (const auto* record = content.imports.textures.find(handle))
            count += reimport(handle, record->settings);
    report(tr("Queued %1 source textures").arg(count));
}

void Workspace::stop(render::ResourcePreparation* preparation)
{
    reimports_.discard(content.imports.textures, preparation);
    controller.stop();
}

EditorContext Workspace::context(render::ResourcePreparation* preparation, bool cpuOnly)
{
    return {content.assets,
            scene,
            preparation,
            content.defaults.defaultMaterial,
            {ShaderBackend::Vulkan, kVulkanProfile},
            cpuOnly,
            &content.imports};
}

void Workspace::advance(render::ResourcePreparation* preparation, bool cpuOnly)
{
    using namespace std::chrono_literals;
    if (loading())
    {
        if (loading_.wait_for(0ms) != std::future_status::ready)
            return;
        try
        {
            auto next = loading_.get();
            const bool replacing = loaded();
            if (replacing)
                stop(preparation);
            content = std::move(next.content);
            scene = std::move(next.scene);
            if (replacing || !requested_.empty())
            {
                controller.resetDomain(context(nullptr, true));
                if (controller.directory().empty())
                    controller.browse(root_, true);
            }
            view.restore(next.pivot, next.distance, next.yaw, next.pitch);
            showGrid = next.grid;
            selection.clear();
            path_ = requested_;
#ifdef Q_OS_MACOS
            // Signing covers bundle resources. Save a copy of the bundled example.
            const auto bundle = filePath(QCoreApplication::applicationDirPath()).parent_path();
            if (path_ == bundle / "Resources/Assets/Scenes/MaterialStudy.rubia")
                path_.clear();
#endif
            changed_ = false;
            undo.clear();
            Q_EMIT documentReset();
            Q_EMIT hierarchyChanged();
            Q_EMIT contentsChanged();
            Q_EMIT selectionChanged();
            Q_EMIT viewChanged();
            report(path_.empty() ? tr("Scene ready") : tr("Opened %1").arg(displayPath(path_)));
        }
        catch (const std::exception& error)
        {
            if (!loaded())
            {
                controller.stop();
                if (!requested_.empty())
                    beginLoad({});
                controller.browse(assetDirectory(), true);
            }
            report(tr("Load failed. %1").arg(text(error.what())), true);
        }
        Q_EMIT documentChanged();
        return;
    }
    if (reimports_.active() || (reimports_.busy() && !controller.busy()))
    {
        auto& registry = content.imports.textures;
        const auto previous = reimports_.active();
        reimports_.process(content.assets, registry, preparation, cpuOnly);
        if (previous && previous != reimports_.active())
        {
            const auto* result = registry.find(previous);
            if (result && result->lastError.empty())
            {
                changed_ = true;
                report(tr("Reimported %1").arg(displayPath(result->sourcePath.filename())));
                Q_EMIT documentChanged();
                Q_EMIT viewChanged();
            }
            else if (result)
                report(tr("Reimport failed. %1").arg(text(result->lastError)), true);
            Q_EMIT contentsChanged();
        }
        return;
    }
    if (!controller.busy() && !controller.browsing())
        return;

    const auto directory = controller.directoryRevision();
    const auto revision = selection.revision();
    const auto notice = controller.messageRevision();
    const auto count = scene.nodes().size();
    const bool pending = controller.busy();
    const auto before = controller.changeRevision();
    controller.update(context(preparation, cpuOnly), selection);
    if (before != controller.changeRevision())
    {
        changed_ = true;
        Q_EMIT documentChanged();
        Q_EMIT viewChanged();
    }
    if (controller.directoryRevision() != directory)
        Q_EMIT directoryChanged();
    if (scene.nodes().size() != count)
    {
        Q_EMIT hierarchyChanged();
        Q_EMIT viewChanged();
    }
    if (selection.revision() != revision)
        Q_EMIT selectionChanged();
    if (auto focus = controller.takeFocus())
    {
        view.frame(*focus);
        Q_EMIT viewChanged();
    }
    if (notice != controller.messageRevision())
        report(text(controller.message()), controller.failed());
    if (pending && !controller.busy())
    {
        Q_EMIT contentsChanged();
        Q_EMIT viewChanged();
    }
}

void Workspace::select(InspectorTarget target, bool follow)
{
    if (follow)
        selection.navigateTo(std::move(target));
    else
        selection.select(std::move(target));
    Q_EMIT selectionChanged();
}

void Workspace::back()
{
    selection.navigateBack();
    Q_EMIT selectionChanged();
}

QRectF Workspace::selectionRect(QSize viewport) const
{
    const auto& target = selection.target();
    std::optional<uint32_t> index;
    if (const auto* instance = std::get_if<SceneNodeTarget>(&target))
        index = instance->nodeIndex;
    if (const auto* node = std::get_if<ModelNodeTarget>(&target))
        index = node->sceneNodeIndex;
    if (!index)
        return {};
    const auto bounds = view.projectedBounds(scene, content.assets, *index);
    if (!bounds)
        return {};
    const auto half = QSizeF(viewport) / 2.0;
    return QRectF(QPointF((1 + bounds->x) * half.width(), (1 - bounds->w) * half.height()),
                  QPointF((1 + bounds->z) * half.width(), (1 - bounds->y) * half.height()))
        .adjusted(-5, -5, 5, 5);
}

void Workspace::frame()
{
    if (scene.nodes().empty())
    {
        view.reset();
        Q_EMIT viewChanged();
    }
    else
        controller.frameScene();
}

void Workspace::import(const fs::path& path, uint32_t parent,
                       EditorAssetController::ImportOptions options)
{
    if (loading() && loaded())
        return;
    if (!loading() && !loaded())
        return report(tr("Import unavailable. Check the default shader errors in Console."), true);
    const auto suffix = QFileInfo(displayPath(path)).suffix().toLower();
    const bool model = suffix == "glb" || suffix == "gltf";
    controller.importFile(path, std::move(options), model, parent);
}

void Workspace::addCube()
{
    if (!loaded() || loading())
        return;
    if (!content.cube)
        content.cube = makeCube(content);
    controller.instantiate(content.cube);
}

void Workspace::transform(uint32_t index, const math::Mat4& matrix)
{
    const auto old = scene.nodes().at(index).localTransform;
    if (old == matrix)
        return;
    undo.push(new NodeEdit(
        tr("Transform"), *this, index, [=](auto& scene) { scene.setLocalTransform(index, matrix); },
        [=](auto& scene) { scene.setLocalTransform(index, old); }));
}

void Workspace::setVisible(uint32_t index, bool visible)
{
    const auto old = scene.nodes().at(index).layerMask;
    const auto mask =
        visible ? render::LayerMask(render::RenderLayer::World) : render::LayerMask::none();
    if (old == mask)
        return;
    undo.push(new NodeEdit(
        tr("Visibility"), *this, index, [=](auto& scene) { scene.setLayerMask(index, mask); },
        [=](auto& scene) { scene.setLayerMask(index, old); }));
}

void Workspace::report(const QString& message, bool error)
{
    if (error)
        qWarning().noquote() << message;
    Q_EMIT logged(message, error);
}
} // namespace rubia::editor::qt
