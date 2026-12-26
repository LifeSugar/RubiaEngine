#include "MainWindow.hpp"
#include "Browser.hpp"
#include "AssetDialogs.hpp"
#include "Inspector.hpp"
#include "Viewport.hpp"
#include "EditorBuildInfo.hpp"
#include "EditorIconData.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QFontDatabase>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTime>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

namespace rubia::editor::qt
{
namespace
{
constexpr auto layoutVersion = 1;
constexpr int sceneRole = Qt::UserRole;
constexpr int modelRole = Qt::UserRole + 1;

void appendModelTree(QTreeWidgetItem* instance, const asset::ModelAsset& model, uint32_t sceneIndex)
{
    // Model parents need not precede their children in a glTF file.
    const auto& nodes = model.nodes();
    std::vector<QTreeWidgetItem*> items;
    items.reserve(nodes.size());
    const auto meshIcon = icon(Glyph::Mesh, "#88b6ab");
    const auto groupIcon = icon(Glyph::Scene, "#8292a7");
    for (uint32_t i = 0; i < nodes.size(); ++i)
    {
        const auto& node = nodes[i];
        auto* item = new QTreeWidgetItem;
        item->setText(0, node.name.empty() ? QObject::tr("Node %1").arg(i + 1) : text(node.name));
        item->setIcon(0, node.meshes.empty() ? groupIcon : meshIcon);
        item->setToolTip(0, item->text(0));
        item->setData(0, sceneRole, sceneIndex);
        item->setData(0, modelRole, i);
        items.push_back(item);
    }
    for (uint32_t i = 0; i < nodes.size(); ++i)
    {
        const auto parent = nodes[i].parent;
        (parent == asset::kInvalidModelNodeIndex ? instance : items.at(parent))->addChild(items[i]);
    }
    if (nodes.size() < 8)
        instance->setExpanded(true);
}

class Hierarchy final : public QTreeWidget
{
public:
    explicit Hierarchy(Workspace& workspace) : workspace_(workspace)
    {
        setAcceptDrops(true);
        setDragDropMode(QAbstractItemView::DropOnly);
        setDefaultDropAction(Qt::CopyAction);
        setDropIndicatorShown(true);
    }
    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->mimeData()->hasUrls())
            event->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent* event) override
    {
        if (event->mimeData()->hasUrls())
            event->acceptProposedAction();
    }
    void dropEvent(QDropEvent* event) override
    {
        const auto* item = itemAt(event->position().toPoint());
        const auto parent = item && item->parent() ? item->data(0, sceneRole).toUInt()
                                                   : scene::kInvalidSceneNodeIndex;
        for (const auto& url : event->mimeData()->urls())
        {
            const auto suffix = QFileInfo(url.toLocalFile()).suffix().toLower();
            if (url.isLocalFile() && (suffix == "glb" || suffix == "gltf"))
            {
                workspace_.import(filePath(url.toLocalFile()), parent);
                event->acceptProposedAction();
            }
        }
    }

private:
    Workspace& workspace_;
};

QHBoxLayout* titleRow(QDockWidget* dock)
{
    return static_cast<QHBoxLayout*>(dock->titleBarWidget()->layout());
}
QWidget* separator()
{
    auto* line = new QFrame;
    line->setObjectName("rule");
    line->setFixedSize(1, 16);
    return line;
}

QToolButton* actionButton(QAction* action, Glyph glyph)
{
    auto* button = tool(glyph, action->text());
    action->setIcon(icon(glyph));
    button->setDefaultAction(action);
    return button;
}
} // namespace

MainWindow::MainWindow(Workspace& workspace, bool shaded, bool rememberLayout)
    : workspace_(workspace), rememberLayout_(rememberLayout)
{
    setObjectName("RubiaEditor");
    setWindowTitle(tr("Untitled Scene — Rubia Editor"));
    QPixmap mark;
    mark.loadFromData(kEditorIconPng, sizeof(kEditorIconPng));
    setWindowIcon(QIcon(mark));
    QApplication::setWindowIcon(windowIcon());
    setMinimumSize(960, 600);
    const QSize available = screen()->availableGeometry().size() - QSize(16, 48);
    resize(QSize(1440, 900).boundedTo(available));
    setDockOptions(AnimatedDocks | AllowNestedDocks);
    setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    viewport_ = new Viewport(workspace, shaded);
    setCentralWidget(viewport_);
    makeHierarchy();
    auto* inspector = new Inspector(workspace);
    right_ = dock("properties", tr("Inspector"), Glyph::Inspect, inspector);
    auto* back = tool(Glyph::Back, tr("Back to previous selection"));
    back->setEnabled(false);
    back->setObjectName("back");
    titleRow(right_)->insertWidget(3, back);
    connect(back, &QToolButton::clicked, &workspace, &Workspace::back);
    connect(&workspace, &Workspace::selectionChanged, this,
            [this, back]
            {
                back->setEnabled(workspace_.selection.canNavigateBack());
                syncSelection();
            });
    makeBrowser();
    connect(browser_, &Browser::sceneRequested, this,
            [this](const QString& path)
            {
                if (confirmDiscard())
                    workspace_.openScene(filePath(path));
            });
    makeToolbar();
    makeStatusBar();
    connect(&workspace, &Workspace::documentChanged, this, &MainWindow::updateDocument);
    connect(&workspace, &Workspace::documentReset, this,
            [this]
            {
                const QSignalBlocker blocker(tree_);
                nodes_.clear();
                tree_->clear();
                filter_->clear();
            });
    updateDocument();
    resetLayout();
    if (rememberLayout_)
    {
        QSettings settings;
        restoreGeometry(settings.value("window/geometry").toByteArray());
        restoreState(settings.value("window/layout").toByteArray(), layoutVersion);
    }
    workspace_.report(tr("Rubia Editor %1").arg(kEngineVersion));
    workspace_.report(tr("Preparing default assets…"));
}

QDockWidget* MainWindow::dock(const char* id, const QString& title, Glyph glyph, QWidget* panel)
{
    auto* item = new QDockWidget(title, this);
    item->setObjectName(id);
    item->setWidget(panel);
    auto* bar = new QWidget;
    bar->setObjectName("strip");
    bar->setFixedHeight(32);
    auto* r = row(bar, 7, 3);
    if (glyph != Glyph::Folder)
    {
        auto* symbol = label({});
        symbol->setPixmap(icon(glyph).pixmap(16, 16));
        r->addWidget(symbol);
        r->addWidget(label(" " + title, "title"));
    }
    r->addStretch();
    auto* detach = tool(Glyph::Float, tr("Float or dock %1").arg(title));
    auto* close = tool(Glyph::Close, tr("Hide %1").arg(title));
    for (auto* button : {detach, close})
    {
        button->setIconSize({13, 13});
        button->setFixedWidth(22);
        r->addWidget(button);
    }
    connect(detach, &QToolButton::clicked, item,
            [item] { item->setFloating(!item->isFloating()); });
    connect(close, &QToolButton::clicked, item, &QDockWidget::hide);
    item->setTitleBarWidget(bar);
    return item;
}

void MainWindow::makeHierarchy()
{
    auto* panel = new QWidget;
    panel->setMinimumWidth(190);
    panel->setObjectName("panel");
    auto* column = new QVBoxLayout(panel);
    column->setContentsMargins(6, 6, 6, 4);
    column->setSpacing(5);
    filter_ = searchBox(tr("Find in scene"));
    filter_->setObjectName("sceneFilter");
    column->addWidget(filter_);
    tree_ = new Hierarchy(workspace_);
    tree_->setObjectName("hierarchy");
    tree_->setHeaderHidden(true);
    tree_->setColumnCount(2);
    tree_->setIndentation(16);
    tree_->setUniformRowHeights(true);
    tree_->setIconSize({15, 15});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    tree_->header()->setMinimumSectionSize(20);
    tree_->setColumnWidth(1, 25);
    column->addWidget(tree_, 1);
    hint_ = label(tr("Drop a GLB or glTF here"), "small");
    hint_->setAlignment(Qt::AlignCenter);
    hint_->setFixedHeight(25);
    column->addWidget(hint_);
    left_ = dock("scene", tr("Hierarchy"), Glyph::Scene, panel);
    count_ = label("0", "count");
    count_->setFixedHeight(17);
    titleRow(left_)->insertWidget(2, count_);
    auto* add = tool(Glyph::Plus, tr("Add cube"));
    add->setEnabled(false);
    titleRow(left_)->insertWidget(4, add);
    connect(add, &QToolButton::clicked, &workspace_, &Workspace::addCube);
    connect(&workspace_, &Workspace::contentsChanged, add,
            [this, add] { add->setEnabled(workspace_.loaded()); });
    connect(&workspace_, &Workspace::hierarchyChanged, this, &MainWindow::updateHierarchy);
    connect(&workspace_, &Workspace::nodeChanged, this, &MainWindow::syncNode);
    connect(filter_, &QLineEdit::textChanged, this, &MainWindow::filterTree);
    connect(tree_, &QTreeWidget::currentItemChanged, this,
            [this](auto* item)
            {
                if (!item || !item->parent())
                    return workspace_.select({});
                const auto index = item->data(0, sceneRole).toUInt();
                if (item->data(0, modelRole).isValid())
                    workspace_.select(ModelNodeTarget{workspace_.scene.nodes()[index].model,
                                                      item->data(0, modelRole).toUInt(), index});
                else
                    workspace_.select(SceneNodeTarget{index});
            });
    connect(tree_, &QTreeWidget::itemClicked, this,
            [this](auto* item, int column)
            {
                if (column != 1 || !item->parent() || item->data(0, modelRole).isValid())
                    return;
                const auto i = item->data(0, sceneRole).toUInt();
                workspace_.setVisible(i, !workspace_.scene.nodes()[i].layerMask);
            });
    updateHierarchy();
}

void MainWindow::updateHierarchy()
{
    const QSignalBlocker blocker(tree_);
    const auto& list = workspace_.scene.nodes();
    auto* root = tree_->topLevelItem(0);
    if (!root)
    {
        root = new QTreeWidgetItem(tree_, {text(workspace_.scene.name())});
        root->setIcon(0, icon(Glyph::Scene, "#e9899d"));
    }
    while (size_t(nodes_.size()) < list.size())
    {
        const auto index = uint32_t(nodes_.size());
        const auto& node = list[index];
        auto* parent = node.parent == scene::kInvalidSceneNodeIndex ? root : nodes_.at(node.parent);
        auto* item = new QTreeWidgetItem(parent, {text(node.name)});
        nodes_.push_back(item);
        item->setIcon(0, icon(Glyph::Cube, "#9fbce6"));
        item->setToolTip(0, text(node.name));
        item->setData(0, sceneRole, index);
        if (node.model)
            appendModelTree(item, workspace_.content.assets.model(node.model), index);
        syncNode(index);
        parent->setExpanded(true);
    }
    count_->setText(QString::number(list.size()));
    hint_->setVisible(list.empty());
    filterTree(filter_->text());
    syncSelection();
}

void MainWindow::syncNode(uint32_t index)
{
    const auto visible = bool(workspace_.scene.nodes().at(index).layerMask);
    auto* item = nodes_.at(index);
    item->setIcon(1, icon(visible ? Glyph::Eye : Glyph::Hidden, visible ? "#a7b3c3" : "#697183"));
    item->setToolTip(1, visible ? tr("Hide instance") : tr("Show instance"));
    item->setForeground(0, QColor(visible ? "#e3e8f0" : "#737f8e"));
}

void MainWindow::syncSelection()
{
    const QSignalBlocker blocker(tree_);
    const auto& target = workspace_.selection.target();
    if (auto* model = std::get_if<ModelNodeTarget>(&target); model && model->sceneNodeIndex)
    {
        for (QTreeWidgetItemIterator it(tree_); *it; ++it)
        {
            auto* item = *it;
            if (item->data(0, modelRole).isValid() &&
                item->data(0, sceneRole).toUInt() == *model->sceneNodeIndex &&
                item->data(0, modelRole).toUInt() == model->nodeIndex)
            {
                tree_->setCurrentItem(item);
                return;
            }
        }
    }
    const auto* node = std::get_if<SceneNodeTarget>(&target);
    if (node && node->nodeIndex < nodes_.size())
    {
        auto* selected = nodes_[node->nodeIndex];
        tree_->setCurrentItem(selected);
        tree_->scrollToItem(selected);
    }
    else
        tree_->setCurrentItem(workspace_.selection.empty() ? tree_->topLevelItem(0) : nullptr);
}

void MainWindow::filterTree(const QString& query)
{
    const QSignalBlocker blocker(tree_);
    for (QTreeWidgetItemIterator it(tree_); *it; ++it)
    {
        auto* item = *it;
        if (!item->parent())
            continue;
        item->setHidden(!item->text(0).contains(query, Qt::CaseInsensitive));
        if (item->isHidden())
            continue;
        for (auto* parent = item->parent(); parent; parent = parent->parent())
        {
            parent->setHidden(false);
            if (!query.isEmpty())
                parent->setExpanded(true);
        }
    }
}

void MainWindow::makeBrowser()
{
    pages_ = new QStackedWidget;
    browser_ = new Browser(workspace_);
    pages_->addWidget(browser_);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setObjectName("console");
    log_->setMaximumBlockCount(1500);
    log_->setLineWrapMode(QPlainTextEdit::NoWrap);
    auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(11);
    log_->setFont(font);
    pages_->addWidget(log_);
    bottom_ = dock("content", tr("Assets and console"), Glyph::Folder, pages_);
    auto* r = titleRow(bottom_);

    filesTab_ = tool(Glyph::Folder, tr("Asset browser"), tr("Assets"));
    logTab_ = tool(Glyph::Console, tr("Console"), tr("Console"));
    for (auto* tab : {filesTab_, logTab_})
    {
        tab->setCheckable(true);
        tab->setObjectName("tab");
    }
    r->insertWidget(0, filesTab_);
    r->insertWidget(1, logTab_);
    auto* clear = tool(Glyph::Minus, tr("Clear console"));
    clear->setVisible(false);
    r->insertWidget(3, clear);
    connect(clear, &QToolButton::clicked, log_, &QPlainTextEdit::clear);
    connect(logTab_, &QToolButton::toggled, clear, &QWidget::setVisible);
    connect(filesTab_, &QToolButton::clicked, this, [this] { showConsole(false); });
    connect(logTab_, &QToolButton::clicked, this, [this] { showConsole(true); });
    showConsole(false);
}

void MainWindow::showConsole(bool console)
{
    pages_->setCurrentIndex(console ? 1 : 0);
    filesTab_->setChecked(!console);
    logTab_->setChecked(console);
}

void MainWindow::makeToolbar()
{
    auto* strip = new QWidget;
    strip->setObjectName("toolbar");
    strip->setFixedHeight(41);
    auto* r = row(strip, 9, 4);
    auto* logo = label({});
    logo->setPixmap(windowIcon().pixmap(24, 24));
    r->addWidget(logo);
    r->addWidget(label("RUBIA", "brand"));
    r->addSpacing(8);
    r->addWidget(separator());
    // QMenuBar can be promoted to the macOS system bar when reparented.
    // Use the same compact, keyboard-accessible menu buttons on all platforms.
    auto makeMenu = [r](const QString& title)
    {
        auto* button = new QToolButton;
        button->setText(title);
        button->setPopupMode(QToolButton::InstantPopup);
        auto* menu = new QMenu(button);
        button->setMenu(menu);
        r->addWidget(button);
        return menu;
    };
    auto* file = makeMenu(tr("File"));
    file->addAction(tr("New scene"), QKeySequence::New, this,
                    [this]
                    {
                        if (confirmDiscard())
                            workspace_.newScene();
                    })
        ->setObjectName("newScene");
    file->addAction(tr("Open scene…"), QKeySequence::Open, this,
                    [this]
                    {
                        const auto path = QFileDialog::getOpenFileName(
                            this, tr("Open scene"), displayPath(workspace_.scenePath()),
                            tr("Rubia scenes (*.rubia)"));
                        if (!path.isEmpty() && confirmDiscard())
                            workspace_.openScene(filePath(path));
                    })
        ->setObjectName("openScene");
    const auto example = Workspace::assetDirectory() / "Scenes/MaterialStudy.rubia";
    if (fs::is_regular_file(example))
        file->addAction(icon(Glyph::Material), tr("Open material study"), this,
                        [this, example]
                        {
                            if (confirmDiscard())
                                workspace_.openScene(example);
                        });
    file->addAction(tr("Save scene"), QKeySequence::Save, this, [this] { save(false); })
        ->setObjectName("saveScene");
    file->addAction(tr("Save scene as…"), QKeySequence::SaveAs, this, [this] { save(true); })
        ->setObjectName("saveAs");
    file->addSeparator();
    file->addAction(tr("Open folder…"), QKeySequence("Ctrl+Shift+O"), browser_,
                    &Browser::chooseDirectory);
    file->addAction(tr("Import assets…"), QKeySequence("Ctrl+I"), browser_, &Browser::importFiles);
    file->addSeparator();
    file->addAction(tr("Close editor"), QKeySequence::Close, this, &QMainWindow::close);
    auto* edit = makeMenu(tr("Edit"));
    auto* undo = workspace_.undo.createUndoAction(this);
    auto* redo = workspace_.undo.createRedoAction(this);
    undo->setShortcuts(QKeySequence::Undo);
    redo->setShortcuts(QKeySequence::Redo);
    edit->addActions({undo, redo});
    auto* view = makeMenu(tr("View"));
    for (auto* dock : {left_, right_, bottom_})
        view->addAction(dock->toggleViewAction());
    view->addSeparator();
    view->addAction(tr("Show console"), QKeySequence("Ctrl+J"), this,
                    [this]
                    {
                        bottom_->show();
                        showConsole(true);
                    });
    view->addAction(tr("Reset layout"), this, &MainWindow::resetLayout);
    for (auto* menu : {file, edit, view})
        addActions(menu->actions());
    r->addWidget(separator());
    r->addWidget(actionButton(undo, Glyph::Undo));
    r->addWidget(actionButton(redo, Glyph::Redo));
    r->addWidget(separator());
    auto* add = tool(Glyph::Plus, tr("Add an instance"), tr("Add"));
    auto* menu = new QMenu(add);
    auto* cube = menu->addAction(icon(Glyph::Cube), tr("Cube"), &workspace_, &Workspace::addCube);
    cube->setObjectName("addCube");
    cube->setEnabled(false);
    connect(&workspace_, &Workspace::contentsChanged, cube,
            [this, cube] { cube->setEnabled(workspace_.loaded()); });
    const auto sample = Workspace::assetDirectory() / "Models/Suzanne.glb";
    if (fs::is_regular_file(sample))
        menu->addAction(icon(Glyph::Mesh), tr("Suzanne sample"), this,
                        [this, sample] { workspace_.import(sample); });
    menu->addSeparator();
    auto* material = menu->addAction(icon(Glyph::Material), tr("PBR material…"), this,
                                     [this] { editMaterial(this, workspace_); });
    auto* shader = menu->addAction(icon(Glyph::Code), tr("Shader material…"), this,
                                   [this] { createShaderMaterial(this, workspace_); });
    material->setObjectName("addMaterial");
    shader->setObjectName("addShaderMaterial");
    for (auto* action : {material, shader})
    {
        action->setEnabled(workspace_.loaded());
        connect(&workspace_, &Workspace::contentsChanged, action,
                [this, action] { action->setEnabled(workspace_.loaded()); });
    }
    menu->addSeparator();
    menu->addAction(icon(Glyph::Import), tr("From file…"), browser_, &Browser::importFiles);
    add->setMenu(menu);
    add->setPopupMode(QToolButton::InstantPopup);
    r->addWidget(add);
    r->addStretch();
    auto* summary = label({}, "small");
    summary->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    auto describe = [this, summary]
    {
        const auto& assets = workspace_.content.assets;
        const auto instances = workspace_.scene.nodes().size();
        const auto materials =
            assets.materialHandles().size() - (workspace_.content.gridMaterial ? 1 : 0);
        const auto textures = assets.textureHandles().size();
        summary->setText(QString("%1 %2    /    %3 %4    /    %5 %6")
                             .arg(instances)
                             .arg(instances == 1 ? tr("instance") : tr("instances"))
                             .arg(materials)
                             .arg(materials == 1 ? tr("material") : tr("materials"))
                             .arg(textures)
                             .arg(textures == 1 ? tr("texture") : tr("textures")));
    };
    connect(&workspace_, &Workspace::contentsChanged, summary, describe);
    connect(&workspace_, &Workspace::hierarchyChanged, summary, describe);
    r->addWidget(summary);
    r->addSpacing(10);
    r->addWidget(separator());
    auto* layout = tool(Glyph::Layout, tr("Restore default panel layout"), tr("Reset layout"));
    connect(layout, &QToolButton::clicked, this, &MainWindow::resetLayout);
    r->addWidget(layout);
    auto* load = tool(Glyph::Import, tr("Import assets"), tr("Import"));
    load->setObjectName("primary");
    load->setIcon(icon(Glyph::Import, "#fff5f6"));
    connect(load, &QToolButton::clicked, browser_, &Browser::importFiles);
    r->addWidget(load);
    setMenuWidget(strip);
}

void MainWindow::makeStatusBar()
{
    auto* bar = statusBar();
    bar->setSizeGripEnabled(false);
    bar->setObjectName("bar");
    bar->setFixedHeight(24);
    auto* light = label({});
    light->setFixedSize(7, 7);
    light->setStyleSheet("background:#79c6a1;border-radius:3px;");
    bar->addWidget(light);
    status_ = label({}, "small");
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* backend = label(viewport_->backend(), "small");
    auto* version = label(QString("v%1  ").arg(kEngineVersion), "small");
    bar->addWidget(status_, 1);
    bar->addPermanentWidget(backend);
    bar->addPermanentWidget(separator());
    bar->addPermanentWidget(version);
    connect(viewport_, &Viewport::backendChanged, this,
            [this, backend] { backend->setText(viewport_->backend()); });
    connect(&workspace_, &Workspace::logged, this,
            [this, light](const QString& message, bool error)
            {
                light->setStyleSheet(error ? "background:#ff8094;border-radius:3px;"
                                           : "background:#79c6a1;border-radius:3px;");
                const auto stamp = QTime::currentTime().toString("HH:mm:ss");
                log_->appendPlainText(
                    QString("%1   %2%3").arg(stamp, error ? tr("Error   ") : "", message));
                status_->setText("  " + message.section('\n', 0, 0));
                status_->setToolTip(message);
                status_->setStyleSheet(error ? "color:#ff8aa0" : "");
            });
}

void MainWindow::resetLayout()
{
    const auto place = [this](QDockWidget* item, Qt::DockWidgetArea area)
    {
        if (item->isFloating())
            item->setFloating(false);
        addDockWidget(area, item);
        item->show();
    };
    place(left_, Qt::LeftDockWidgetArea);
    place(right_, Qt::RightDockWidgetArea);
    place(bottom_, Qt::BottomDockWidgetArea);
    resizeDocks({left_, right_}, {238, 307}, Qt::Horizontal);
    resizeDocks({bottom_}, {224}, Qt::Vertical);
}

void MainWindow::updateDocument()
{
    const auto& path = workspace_.scenePath();
    const auto name = path.empty() ? text(workspace_.scene.name()) : displayPath(path.filename());
    setWindowTitle(tr("%1[*] — Rubia Editor").arg(name));
    setWindowModified(workspace_.modified());
    if (auto* root = tree_->topLevelItem(0))
        root->setText(0, path.empty() ? text(workspace_.scene.name()) : displayPath(path.stem()));
    const bool enabled = !workspace_.loading();
    for (auto* widget : {left_, right_, bottom_})
        widget->setEnabled(enabled);
    menuWidget()->setEnabled(enabled);
    for (auto* action : actions())
        if (action->shortcut() != QKeySequence::Close && !action->objectName().isEmpty())
            action->setEnabled(enabled);
}

bool MainWindow::save(bool saveAs)
{
    auto path = displayPath(workspace_.scenePath());
    if (saveAs || path.isEmpty())
    {
        QFileDialog dialog(this, tr("Save scene"), path.isEmpty() ? tr("Untitled.rubia") : path,
                           tr("Rubia scenes (*.rubia)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("rubia");
        if (dialog.exec() != QDialog::Accepted)
            return false;
        path = dialog.selectedFiles().value(0);
        if (path.isEmpty())
            return false;
    }
    return workspace_.saveScene(filePath(path));
}

bool MainWindow::confirmDiscard()
{
    if (!workspace_.modified() && (!workspace_.busy() || workspace_.loading()))
        return true;
    const auto answer = QMessageBox::warning(
        this, tr("Unsaved scene"), tr("Save your changes before closing this scene?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save(false));
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!confirmDiscard())
    {
        event->ignore();
        return;
    }
    if (rememberLayout_)
    {
        QSettings settings;
        settings.setValue("window/geometry", saveGeometry());
        settings.setValue("window/layout", saveState(layoutVersion));
    }
    viewport_->shutdown();
    QMainWindow::closeEvent(event);
}
} // namespace rubia::editor::qt
