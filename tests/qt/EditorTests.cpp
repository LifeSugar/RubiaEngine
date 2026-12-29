#include "MainWindow.hpp"
#include "Workspace.hpp"
#include "content/MaterialTools.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

#include <QApplication>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QTreeWidget>
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace rubia;
using namespace rubia::editor::qt;
namespace
{
void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

template <class T> T* get(QWidget& window, const char* name)
{
    auto* widget = window.findChild<T*>(name);
    require(widget, name);
    return widget;
}
void settle(Workspace& workspace, bool expectDefaults = true)
{
    QElapsedTimer clock;
    clock.start();
    do
    {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(3);
        require(clock.elapsed() < 30000, "editor did not become idle");
    } while (workspace.busy() || workspace.controller.browsing());
    QApplication::processEvents();
    require(workspace.loaded() == expectDefaults, "unexpected default asset loading result");
}
void snapshot(QWidget& window, const QString& suffix)
{
    if (const auto path = qEnvironmentVariable("RUBIA_TEST_CAPTURE"); !path.isEmpty())
        require(window.grab().save(path + suffix + ".png"), "failed to save test capture");
}

void checkModelTextures(Workspace& workspace)
{
    QTemporaryDir temp;
    require(workspace.newScene(), "could not start model scene");
    settle(workspace);
    const auto folder = filePath(temp.path());
    const auto model = Workspace::assetDirectory() / "DamagedHelmet_extracted";
    fs::copy_file(model / "DamagedHelmet.bin", folder / "DamagedHelmet.bin");
    QFile file(displayPath(model / "DamagedHelmet.gltf"));
    require(file.open(QFile::ReadOnly), "glTF fixture");
    auto gltf = QJsonDocument::fromJson(file.readAll()).object();
    auto images = gltf["images"].toArray();
    QImage pixels(16, 16, QImage::Format_RGBA8888);
    pixels.fill(QColor("#ed6755"));
    for (int i = 0; i < images.size(); ++i)
    {
        QString uri = QString("map%1.png").arg(i);
        const auto path = temp.filePath(uri);
        require(pixels.save(path), "glTF image fixture");
        if (!i)
        {
            QFile input(path);
            require(input.open(QFile::ReadOnly), "encoded image");
            uri = "data:image/png;base64," + QString::fromLatin1(input.readAll().toBase64());
        }
        images.replace(i, QJsonObject{{"uri", uri}, {"mimeType", "image/png"}});
    }
    gltf["images"] = images;
    QFile output(temp.filePath("model.gltf"));
    require(output.open(QFile::WriteOnly) && output.write(QJsonDocument(gltf).toJson()) > 0,
            "write glTF");
    output.close();
    workspace.import(filePath(output.fileName()));
    settle(workspace);
    auto& c = workspace.content;
    const auto& source = c.imports.sources.back();
    require(source.textures.size() == 5 && !source.materials.empty(), "model import textures");
    int embedded = 0;
    const auto handle = source.materials.front();
    auto info = editor::materialFields(c.assets, c.defaults.materialTemplate, handle);
    info.name = "Edited helmet";
    workspace.controller.updateMaterial(handle, std::move(info));
    settle(workspace);
    workspace.reimportTextures(handle);
    settle(workspace);
    for (auto h : source.textures)
    {
        const auto* record = c.imports.textures.find(h);
        require(record && record->revision == 1, "external/embedded texture reimport failed");
        embedded += record->embeddedImage.has_value();
    }
    require(embedded == 1, "missing embedded image provenance");
    const auto scene = folder / "model.rubia";
    require(workspace.saveScene(scene) && workspace.openScene(scene), "model scene save");
    const auto domain = c.assets.domain();
    settle(workspace);
    require(c.assets.domain() != domain &&
                c.assets.material(c.imports.sources.back().materials.front()).name() ==
                    "Edited helmet",
            "model material changes lost");
}

void checkDocument(MainWindow& window, Workspace& workspace)
{
    using namespace asset;
    QTemporaryDir temp;
    const auto path = temp.filePath("纹理.png");
    auto writeImage = [&](QColor color)
    {
        QImage image(32, 16, QImage::Format_RGBA8888);
        image.fill(color);
        require(image.save(path), "write PNG");
    };
    writeImage(QColor("#e04968"));
    workspace.import(filePath(path));
    settle(workspace);
    auto& c = workspace.content;
    auto& assets = c.assets;
    auto h = std::get<TextureAssetHandle>(workspace.selection.target());
    require(c.imports.textures.find(h), "source texture registration");
    require(workspace.modified(), "missing dirty flag");

    QTimer::singleShot(50,
                       []
                       {
                           auto* dialog = QApplication::activeModalWidget();
                           get<QCheckBox>(*dialog, "generateMipmaps")->setChecked(true);
                           get<QComboBox>(*dialog, "encoding")->setCurrentIndex(2);
                           snapshot(*dialog, "-texture");
                           get<QComboBox>(*dialog, "encoding")->setCurrentIndex(0);
                           get<QPushButton>(*dialog, "applyAsset")->click();
                       });
    get<QToolButton>(window, "textureSettings")->click();
    settle(workspace);
    require(assets.texture(h).mipLevels().size() == 6, "reimport did not rebuild mip chain");
    const auto* record = c.imports.textures.find(h);
    require(record && record->revision == 1 && fs::exists(record->cookedPath),
            "cooked file missing");
    const auto version = assets.version(h);
    QFile cache(displayPath(record->cookedPath));
    require(cache.open(QFile::ReadOnly), "cache read");
    const auto bytes = cache.readAll();
    cache.close();
    QFile::remove(path);
    get<QToolButton>(window, "reimportTexture")->click();
    settle(workspace);
    require(assets.isCurrent(version) && record->revision == 1 && !record->lastError.empty() &&
                cache.open(QFile::ReadOnly) && cache.readAll() == bytes,
            "failed reimport changed published data");
    cache.close();
    writeImage(QColor("#265fb6"));
    QTimer::singleShot(50,
                       []
                       {
                           auto* dialog = QApplication::activeModalWidget();
                           get<QLineEdit>(*dialog, "materialName")->setText("Rose ceramic");
                           get<QDoubleSpinBox>(*dialog, "roughnessFactor")->setValue(0.38);
                           get<QDoubleSpinBox>(*dialog, "baseColorFactor1")->setValue(0.18);
                           get<QDoubleSpinBox>(*dialog, "baseColorFactor2")->setValue(0.26);
                           auto* binding = get<QComboBox>(*dialog, "baseColorTexture");
                           binding->setCurrentIndex(binding->count() - 1);
                           snapshot(*dialog, "-material");
                           get<QPushButton>(*dialog, "applyAsset")->click();
                       });
    auto* add = window.findChild<QAction*>("addMaterial");
    require(add, "missing material action");
    add->trigger();
    settle(workspace);
    const auto material = std::get<MaterialAssetHandle>(workspace.selection.target());
    require(assets.material(material).name() == "Rose ceramic", "material creation failed");
    workspace.controller.assignMaterial(1, material);
    settle(workspace);
    get<QToolButton>(window, "reimportTextures")->click();
    settle(workspace);
    require(record->revision == 2 && record->lastError.empty(), "batch reimport failed");
    QTimer::singleShot(50,
                       []
                       {
                           auto* dialog = QApplication::activeModalWidget();
                           get<QDoubleSpinBox>(*dialog, "metallicFactor")->setValue(0.625);
                           get<QComboBox>(*dialog, "surfaceMode")->setCurrentIndex(1);
                           get<QPushButton>(*dialog, "applyAsset")->click();
                       });
    get<QToolButton>(window, "editMaterial")->click();
    settle(workspace);
    require(assets.contentRevision(material) > 1 &&
                workspace.scene.nodes()[1].materialOverride == material &&
                assets.material(material).renderState().alphaClipEnabled,
            "material edit lost binding");
    const auto edited = assets.version(material);
    auto bad = editor::materialFields(assets, c.defaults.materialTemplate, material);
    bad.textures.clear();
    workspace.controller.updateMaterial(material, std::move(bad));
    settle(workspace);
    require(workspace.controller.failed() && assets.isCurrent(edited),
            "invalid edit replaced material");
    const auto shader = Workspace::assetDirectory() / "shaders/editor_unlit.hlsl";
    workspace.import(shader, scene::kInvalidSceneNodeIndex, {ShaderStage::Vertex, "VSMain"});
    workspace.import(shader, scene::kInvalidSceneNodeIndex, {ShaderStage::Fragment, "PSMain"});
    settle(workspace);
    require(!workspace.controller.failed(), "shader import failed");
    QTimer::singleShot(50,
                       []
                       {
                           auto* dialog = QApplication::activeModalWidget();
                           for (auto name : {"vertexShader", "fragmentShader"})
                           {
                               auto* combo = get<QComboBox>(*dialog, name);
                               combo->setCurrentIndex(combo->count() - 1);
                           }
                           auto* apply = get<QPushButton>(*dialog, "applyAsset");
                           apply->click();
                           apply->click();
                           QTimer::singleShot(
                               50,
                               []
                               {
                                   auto* fields = QApplication::activeModalWidget();
                                   auto* combo = get<QComboBox>(*fields, "colorTexture");
                                   combo->setCurrentIndex(combo->count() - 1);
                                   get<QLineEdit>(*fields, "materialName")->setText("Unlit");
                                   get<QPushButton>(*fields, "applyAsset")->click();
                               });
                       });
    window.findChild<QAction*>("addShaderMaterial")->trigger();
    settle(workspace);
    const auto custom = std::get<MaterialAssetHandle>(workspace.selection.target());
    require(assets.material(custom).name() == "Unlit", "custom shader failed");
    workspace.controller.assignMaterial(0, custom);
    auto imported =
        editor::materialFields(assets, c.defaults.materialTemplate, c.defaults.defaultMaterial);
    imported.name = "Edited fallback";
    workspace.controller.updateMaterial(c.defaults.defaultMaterial, std::move(imported));
    workspace.controller.instantiate(c.cube, 1);
    settle(workspace);
    workspace.setVisible(2, false);
    math::Mat4 local(1);
    local[3].x = 3.25f;
    workspace.transform(2, local);
    workspace.view.pan(0.2f, 0.1f);
    workspace.showGrid = false;
    const auto pivot = workspace.view.pivot();
    const auto scenePath = filePath(temp.filePath("项目.rubia"));
    require(workspace.saveScene(scenePath) && !workspace.modified(), "scene save failed");
    QFile sceneFile(displayPath(scenePath));
    require(sceneFile.open(QFile::ReadOnly), "scene read");
    const auto saved = sceneFile.readAll();
    sceneFile.close();
    require(!saved.contains(path.toUtf8()) && saved.contains(QString("纹理.png").toUtf8()),
            "absolute texture path");
    auto oldDomain = assets.domain();
    require(workspace.newScene(), "new scene rejected");
    settle(workspace);
    require(workspace.scene.nodes().empty() && !workspace.modified() && !workspace.undo.canUndo() &&
                workspace.selection.empty() && oldDomain != assets.domain(),
            "old domain not cleared");
    require(workspace.openScene(scenePath), "open scene rejected");
    settle(workspace);
    const auto& nodes = workspace.scene.nodes();
    require(nodes.size() == 3 && nodes[2].parent == 1 && !nodes[2].layerMask &&
                nodes[2].localTransform == local && !workspace.showGrid &&
                workspace.view.pivot() == pivot && !workspace.modified(),
            "scene state lost");
    require(get<QTreeWidget>(window, "hierarchy")->topLevelItem(0)->childCount() == 2,
            "stale hierarchy");
    const auto restored = nodes[1].materialOverride;
    const auto& mat = assets.material(restored);
    require(mat.name() == "Rose ceramic" && mat.renderState().alphaClipEnabled &&
                assets.material(c.defaults.defaultMaterial).name() == "Edited fallback",
            "material state lost");
    const auto info = editor::materialFields(assets, mat.materialTemplate(), restored);
    bool found = false;
    for (const auto& param : info.parameters)
        if (param.name == "metallicFactor")
            found = std::get<float>(param.value) == 0.625f;
    require(found, "material parameters lost");
    const auto unlit = nodes[0].materialOverride;
    require(assets.material(unlit).name() == "Unlit" &&
                assets.material(unlit).materialTemplate() != c.defaults.materialTemplate,
            "custom material lost");
    auto image = assets.material(unlit).textures().at(0);
    require(c.imports.textures.find(image) &&
                c.imports.textures.find(image)->settings.generateMipmaps &&
                assets.texture(image).mipLevels().size() == 6,
            "cooked settings lost");
    workspace.setVisible(2, true);
    oldDomain = assets.domain();
    QFile::remove(path);
    require(workspace.openScene(scenePath), "missing-source test");
    settle(workspace);
    require(workspace.modified() && assets.domain() == oldDomain &&
                workspace.scenePath() == scenePath && workspace.undo.canUndo(),
            "failed load destroyed current edits");
    writeImage(Qt::red);
    QFile malformed(temp.filePath("corrupt.rubia"));
    auto invalid = QJsonDocument::fromJson(saved).object();
    auto objects = invalid["nodes"].toArray();
    auto node = objects.at(0).toObject();
    node["parent"] = 0;
    objects.replace(0, node);
    invalid["nodes"] = objects;
    require(malformed.open(QFile::WriteOnly) &&
                malformed.write(QJsonDocument(invalid).toJson()) > 0,
            "malformed scene write");
    malformed.close();
    workspace.openScene(filePath(malformed.fileName()));
    settle(workspace);
    require(assets.domain() == oldDomain && workspace.modified(), "cyclic parent accepted");
    require(!workspace.saveScene(filePath(temp.path())) && workspace.modified() &&
                workspace.scenePath() == scenePath,
            "failed save cleared dirty flag");
    QTimer::singleShot(50,
                       []
                       {
                           auto* prompt =
                               qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                           prompt->button(QMessageBox::Cancel)->click();
                       });
    require(!window.close() && workspace.modified(), "cancel did not protect unsaved changes");
    workspace.undo.undo();
    require(!workspace.modified(), "undo to saved revision should be clean");
}

void checkStartupAndLayout()
{
    {
        const auto root = Workspace::assetDirectory();
        Workspace workspace(false, root, root / "Scenes/MaterialStudy.rubia");
        MainWindow window(workspace, false, false);
        window.show();
        settle(workspace);
        require(workspace.scene.nodes().size() == 6 && !workspace.modified(), "startup scene");
        get<QListWidget>(window, "rail")->setCurrentRow(2);
        const auto first = workspace.scene.nodes()[0].materialOverride;
        workspace.select(first);
        window.resize(1360, 820);
        settle(workspace);
        snapshot(window, "-workspace");
        window.close();
    }
    QTemporaryDir temp;
    require(temp.isValid(), "temporary settings folder");
    QApplication::setOrganizationName("RubiaEditorTests");
    QApplication::setApplicationName("Layout");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    const auto root = filePath(temp.path());
    const auto sample = Workspace::assetDirectory() / "Models/Suzanne.glb";
    {
        Workspace broken(false, root);
        MainWindow window(broken, false, true);
        bool failed = false;
        QObject::connect(&broken, &Workspace::logged,
                         [&failed](const QString&, bool error) { failed |= error; });
        broken.import(sample);
        window.show();
        settle(broken, false);
        require(failed && broken.scene.nodes().empty() && !broken.controller.files().empty(),
                "missing defaults left the workspace blocked");
        broken.import(sample);
        require(!broken.controller.busy(), "import queued without a default material");
        get<QDockWidget>(window, "properties")->hide();
        window.close();
    }
    fs::copy(Workspace::assetDirectory() / "shaders", root / "shaders",
             fs::copy_options::recursive);
    fs::remove(root / "shaders/editor_grid.hlsl");
    {
        Workspace workspace(true, root);
        MainWindow window(workspace, false, true);
        workspace.import(sample);
        window.show();
        settle(workspace);
        require(!workspace.content.gridError.isEmpty() && workspace.scene.nodes().size() == 1,
                "grid shader failure blocked wireframe imports");
        require(get<QDockWidget>(window, "properties")->isHidden(), "dock visibility not restored");
        window.resetLayout();
        require(get<QDockWidget>(window, "properties")->isVisible(), "layout reset failed");
        require(workspace.saveScene(root / "layout.rubia"), "save scene before closing");
        window.close();
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    applyTheme(app);
    try
    {
        Workspace workspace(false);
        MainWindow window(workspace, false, false);
        window.resize(1360, 820);
        window.show();
        settle(workspace);
        require(workspace.scene.nodes().empty(), "new scene should be empty");
        require(get<QListWidget>(window, "assets")->count() > 0, "empty asset list");
        require(get<QDockWidget>(window, "properties")->isVisible(), "inspector missing");
        snapshot(window, "-empty");
        workspace.import(Workspace::assetDirectory() / "Models/Suzanne.glb");
        settle(workspace);
        auto* tree = get<QTreeWidget>(window, "hierarchy");
        require(tree->topLevelItem(0)->childCount() == 1, "imported model missing from hierarchy");
        require(tree->currentItem() == tree->topLevelItem(0)->child(0),
                "selection was not synchronized");
        require(workspace.view.pick(workspace.scene, workspace.content.assets, 0, 0) == 0,
                "center pick failed");
        snapshot(window, "-model");
        auto* menu = get<QToolButton>(window, "camera")->menu();
        require(menu && !menu->actions().isEmpty(), "camera menu missing");
        const auto actions = menu->actions();
        auto top = std::find_if(actions.cbegin(), actions.cend(),
                                [](const QAction* action) { return action->text() == "Top"; });
        require(top != actions.cend(), "top camera angle missing");
        (*top)->trigger();
        require(workspace.view.ray(0, 0).y < -0.999f, "camera action did not change the view");
        actions.first()->trigger();
        auto* grid = get<QToolButton>(window, "grid");
        grid->click();
        require(!workspace.showGrid && workspace.selectionRect({800, 512}).isValid(),
                "hiding the grid also hid selection feedback");
        grid->click();
        auto* instance = tree->currentItem();
        require(instance->childCount() > 0, "model hierarchy missing");
        tree->setCurrentItem(instance->child(0));
        require(std::holds_alternative<editor::ModelNodeTarget>(workspace.selection.target()),
                "model node selection lost");
        tree->setCurrentItem(instance);
        settle(workspace);
        auto* list = get<QToolButton>(window, "listView");
        list->click();
        require(get<QListWidget>(window, "assets")->viewMode() == QListView::ListMode,
                "compact list did not switch");
        list->click();
        auto* x = get<QDoubleSpinBox>(window, "transform00");
        x->setValue(2.125);
        require(workspace.scene.nodes()[0].localTransform[3].x == 2.125f, "transform edit lost");
        workspace.undo.undo();
        require(x->value() == 0, "undo failed to update inspector");
        workspace.undo.redo();
        require(x->value() == 2.125, "redo failed to update inspector");
        auto* rotation = get<QDoubleSpinBox>(window, "transform11");
        auto* scale = get<QDoubleSpinBox>(window, "transform22");
        rotation->setValue(45);
        scale->setValue(1.25);
        require(rotation->value() == 45 && scale->value() == 1.25 && x->value() == 2.125,
                "rotation or scale edit lost another component");
        get<QToolButton>(window, "resetTransform")->click();
        require(x->value() == 0 && rotation->value() == 0 && scale->value() == 1,
                "reset transform failed");
        workspace.undo.undo();
        require(rotation->value() == 45 && scale->value() == 1.25, "transform reset undo failed");
        workspace.setVisible(0, false);
        require(!workspace.scene.nodes()[0].layerMask, "visibility edit lost");
        workspace.undo.undo();
        require(bool(workspace.scene.nodes()[0].layerMask), "visibility undo failed");
        auto* search = get<QLineEdit>(window, "sceneFilter");
        search->setText("no-such-node");
        require(tree->topLevelItem(0)->child(0)->isHidden(), "scene filter failed");
        search->clear();
        workspace.addCube();
        settle(workspace);
        require(workspace.scene.nodes().size() == 2, "second model failed");
        workspace.import(Workspace::assetDirectory() / "Missing/does-not-exist.glb");
        settle(workspace);
        require(workspace.controller.failed() && workspace.scene.nodes().size() == 2,
                "bad import replaced the scene or lost the failure status");
        workspace.controller.assignMaterial(1, workspace.content.defaults.defaultMaterial);
        settle(workspace);
        require(!workspace.controller.failed() && workspace.scene.nodes()[1].materialOverride ==
                                                      workspace.content.defaults.defaultMaterial,
                "controller did not recover after failed import");
        window.resize(960, 600);
        settle(workspace);
        snapshot(window, "-compact");
        auto* properties = get<QDockWidget>(window, "properties");
        properties->hide();
        window.resetLayout();
        require(properties->isVisible(), "reset did not restore hidden panels");
        checkDocument(window, workspace);
        checkModelTextures(workspace);
        window.close();
        checkStartupAndLayout();
        std::cout << "Editor workspace passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
