#include "Browser.hpp"
#include "AssetDialogs.hpp"
#include "MaterialSwatch.hpp"
#include "content/MaterialTools.hpp"
#include "Theme.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace rubia::editor::qt
{
namespace
{
enum Source
{
    Files,
    Models,
    Materials,
    Textures
};
class FileTiles final : public QListWidget
{
public:
    FileTiles() { setList(false); }
    void setList(bool list)
    {
        setViewMode(list ? QListView::ListMode : QListView::IconMode);
        setMovement(QListView::Static);
        setResizeMode(QListView::Adjust);
        setWrapping(!list);
        setFlow(list ? QListView::TopToBottom : QListView::LeftToRight);
        setUniformItemSizes(true);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setGridSize(list ? QSize() : QSize(106, 78));
        setIconSize(list ? QSize(18, 18) : QSize(47, 44));
        setWordWrap(false);
        setTextElideMode(Qt::ElideMiddle);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    QMimeData* mimeData(const QList<QListWidgetItem*>& selected) const override
    {
        auto* data = new QMimeData;
        if (!selected.isEmpty())
        {
            const auto url = selected.first()->data(Qt::UserRole).toUrl();
            if (url.isLocalFile())
                data->setUrls({url});
        }
        return data;
    }
};

QIcon folderIcon()
{
    QPixmap image(144, 136);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(3, 3);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#987047"));
    p.drawRoundedRect(QRectF(3, 7, 17, 10), 3, 3);
    p.drawRoundedRect(QRectF(3, 11, 42, 26), 3, 3);
    p.setBrush(QColor("#f9dfb1"));
    p.drawRoundedRect(QRectF(6, 13, 36, 13), 2, 2);
    QLinearGradient front(0, 15, 0, 38);
    front.setColorAt(0, QColor("#deb478"));
    front.setColorAt(1, QColor("#bc8a51"));
    p.setBrush(front);
    p.drawRoundedRect(QRectF(2, 15, 44, 24), 3, 3);
    p.end();
    return QIcon(image);
}

QIcon textureIcon(const asset::TextureAsset& texture)
{
    if (texture.format() != asset::TextureFormat::RGBA8UNorm)
        return icon(Glyph::Texture, "#91c8b0");
    QImage image(reinterpret_cast<const uchar*>(texture.payload().data()), int(texture.width()),
                 int(texture.height()), QImage::Format_RGBA8888);
    return QIcon(
        QPixmap::fromImage(image.scaled(120, 120, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}
} // namespace

Browser::Browser(Workspace& workspace) : workspace_(workspace)
{
    setObjectName("panel");
    auto* outer = row(this, 0, 0);
    rail_ = new QListWidget;
    rail_->setObjectName("rail");
    rail_->setFixedWidth(114);
    rail_->setIconSize({15, 15});
    rail_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (const auto& entry : {std::pair{Glyph::Folder, tr("Files")},
                              {Glyph::Cube, tr("Models")},
                              {Glyph::Material, tr("Materials")},
                              {Glyph::Texture, tr("Textures")}})
        new QListWidgetItem(icon(entry.first), entry.second, rail_);
    rail_->setCurrentRow(Files);
    outer->addWidget(rail_);
    auto* column = new QVBoxLayout;
    column->setSpacing(0);
    outer->addLayout(column, 1);
    auto* header = new QWidget;
    header->setFixedHeight(34);
    header->setObjectName("panel");
    auto* tools = row(header, 5, 2);
    tools->setContentsMargins(5, 3, 5, 4);
    up_ = tool(Glyph::Up, tr("Parent folder"));
    refresh_ = tool(Glyph::Reload, tr("Refresh folder"));
    auto* open = tool(Glyph::Open, tr("Open folder"));
    tools->addWidget(up_);
    tools->addWidget(refresh_);
    tools->addWidget(open);
    auto* create = tool(Glyph::Plus, tr("New PBR material"), tr("Material"));
    create->setObjectName("newMaterial");
    create->hide();
    tools->addWidget(create);
    connect(rail_, &QListWidget::currentRowChanged, create,
            [create](int i) { create->setVisible(i == Materials); });
    connect(create, &QToolButton::clicked, this, [this] { editMaterial(window(), workspace_); });
    path_ = new QLineEdit;
    path_->setObjectName("folderPath");
    path_->setAccessibleName(tr("Current folder"));
    path_->setToolTip(tr("Type a folder path and press Enter"));
    path_->setStyleSheet(
        "QLineEdit:!focus { background:transparent; border-color:transparent; color:#b3bcc8; }");
    path_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    tools->addSpacing(4);
    tools->addWidget(path_, 1);
    search_ = searchBox(tr("Filter assets"));
    search_->setObjectName("assetFilter");
    search_->setMaximumWidth(186);
    tools->addWidget(search_);
    list_ = tool(Glyph::List, tr("Compact list"));
    list_->setObjectName("listView");
    list_->setCheckable(true);
    tools->addWidget(list_);
    column->addWidget(header);
    items_ = new FileTiles;
    items_->setObjectName("assets");
    column->addWidget(items_, 1);
    connect(list_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                static_cast<FileTiles*>(items_)->setList(checked);
                refresh();
            });
    connect(path_, &QLineEdit::returnPressed, this,
            [this]
            {
                const auto typed = filePath(path_->text());
                if (!typed.empty())
                    browse(typed.is_absolute() ? typed : workspace_.controller.directory() / typed);
                path_->clearFocus();
            });
    connect(path_, &QLineEdit::editingFinished, this,
            [this]
            {
                if (!path_->isReadOnly())
                    path_->setText(displayPath(workspace_.controller.directory()));
            });
    connect(up_, &QToolButton::clicked, this,
            [this] { browse(workspace_.controller.directory().parent_path()); });
    connect(refresh_, &QToolButton::clicked, this,
            [this] { browse(workspace_.controller.directory()); });
    connect(open, &QToolButton::clicked, this, &Browser::chooseDirectory);
    connect(search_, &QLineEdit::textChanged, this,
            [this](const QString& query)
            {
                for (int i = 0; i < items_->count(); ++i)
                    items_->item(i)->setHidden(
                        !items_->item(i)->text().contains(query, Qt::CaseInsensitive));
            });
    connect(rail_, &QListWidget::currentRowChanged, this,
            [this]
            {
                search_->clear();
                refresh();
            });
    connect(items_, &QListWidget::itemActivated, this,
            [this](auto* item) { activate(items_->row(item)); });
    connect(items_, &QListWidget::currentRowChanged, this,
            [this](int index)
            {
                if (index >= 0 && index < int(targets_.size()))
                    workspace_.select(targets_[index]);
            });
    connect(&workspace_, &Workspace::directoryChanged, this, &Browser::refresh);
    connect(&workspace_, &Workspace::contentsChanged, this,
            [this]
            {
                if (rail_->currentRow() != Files)
                    refresh();
            });
    refresh();
}

void Browser::refresh()
{
    const QSignalBlocker blocker(items_);
    items_->clear();
    targets_.clear();
    paths_.clear();
    const auto source = rail_->currentRow();
    const auto& assets = workspace_.content.assets;
    const auto& controller = workspace_.controller;
    const bool files = source == Files;
    path_->setReadOnly(!files);
    items_->setDragEnabled(files);
    up_->setVisible(files);
    refresh_->setVisible(files);
    auto add = [&](QIcon image, const QString& name, const QString& hint)
    {
        auto* item = new QListWidgetItem(image, name, items_);
        if (!list_->isChecked())
        {
            item->setSizeHint({102, 74});
            item->setTextAlignment(Qt::AlignHCenter);
        }
        item->setToolTip(hint);
        item->setHidden(!name.contains(search_->text(), Qt::CaseInsensitive));
        return item;
    };
    if (files)
    {
        const auto dir = controller.directory();
        up_->setEnabled(!dir.empty() && dir.parent_path() != dir);
        refresh_->setEnabled(!dir.empty());
        const auto pretty = displayPath(dir);
        path_->setToolTip(pretty);
        path_->setText(pretty);
        path_->setPlaceholderText(tr("Reading files…"));
        path_->setCursorPosition(pretty.size());
        const auto folder = folderIcon();
        const auto cube = icon(Glyph::Cube, "#90b7e8");
        const auto shader = icon(Glyph::Code, "#bc99e8");
        const auto texture = icon(Glyph::Texture, "#83c6ac");
        for (const auto& entry : controller.files())
        {
            const auto ext = displayPath(entry.path.extension()).toLower();
            auto image = folder;
            if (!entry.directory)
            {
                if (ext == ".rubia")
                    image = icon(Glyph::Scene, "#ee8c9e");
                else if (ext == ".glb" || ext == ".gltf")
                    image = cube;
                else if (ext == ".hlsl" || ext == ".slang" || ext == ".spv")
                    image = shader;
                else
                    image = texture;
            }
            paths_.push_back(entry.path);
            auto* item = add(image, displayPath(entry.path.filename()), displayPath(entry.path));
            item->setData(Qt::UserRole, QUrl::fromLocalFile(displayPath(entry.path)));
        }
    }
    else
    {
        path_->setText(tr("Session  /  %1").arg(rail_->currentItem()->text()));
        path_->setToolTip(tr("Assets in the current session"));
        if (source == Models)
            for (auto handle : assets.modelHandles())
            {
                targets_.emplace_back(handle);
                add(icon(Glyph::Cube, "#90b7e8"), text(assets.model(handle).name()),
                    tr("Double-click to create an instance"));
            }
        if (source == Materials)
            for (auto handle : assets.materialHandles())
            {
                if (handle == workspace_.content.gridMaterial)
                    continue;
                targets_.emplace_back(handle);
                const auto schema = assets.material(handle).materialTemplate();
                const auto glyph =
                    schema == workspace_.content.defaults.materialTemplate
                        ? QIcon(materialSwatch(assets, materialFields(assets, schema, handle), 68))
                        : icon(Glyph::Material, "#ee8c9e");
                add(glyph, text(assets.material(handle).name()),
                    tr("Double-click to edit material"));
            }
        if (source == Textures)
            for (auto handle : assets.textureHandles())
            {
                targets_.emplace_back(handle);
                const auto& texture = assets.texture(handle);
                add(textureIcon(texture), text(texture.name()),
                    QString("%1 × %2").arg(texture.width()).arg(texture.height()));
            }
    }
}

void Browser::activate(int index)
{
    if (index < 0)
        return;
    if (index < int(paths_.size()))
    {
        if (workspace_.controller.files()[index].directory)
            browse(paths_[index]);
        else
            openFile(paths_[index]);
    }
    else if (index < int(targets_.size()))
    {
        if (auto* model = std::get_if<asset::ModelAssetHandle>(&targets_[index]))
            workspace_.controller.instantiate(*model);
        else if (auto* material = std::get_if<asset::MaterialAssetHandle>(&targets_[index]))
            editMaterial(window(), workspace_, *material);
        else if (auto* texture = std::get_if<asset::TextureAssetHandle>(&targets_[index]))
        {
            workspace_.select(*texture);
            editTexture(window(), workspace_, *texture);
        }
    }
}

void Browser::browse(const fs::path& path)
{
    rail_->setCurrentRow(Files);
    search_->clear();
    workspace_.controller.browse(path, true);
}

void Browser::chooseDirectory()
{
    const auto folder = QFileDialog::getExistingDirectory(
        this, tr("Open asset folder"), displayPath(workspace_.controller.directory()));
    if (!folder.isEmpty())
        browse(filePath(folder));
}

void Browser::importFiles()
{
    const auto files = QFileDialog::getOpenFileNames(
        this, tr("Import assets"), displayPath(workspace_.controller.directory()),
        tr("Assets (*.glb *.gltf *.png *.jpg *.jpeg *.bmp *.tga *.ktx2 *.hlsl *.slang *.spv)"));
    for (const auto& file : files)
        openFile(filePath(file));
}

void Browser::openFile(fs::path file, bool requestOptions)
{
    const auto suffix = displayPath(file.extension()).toLower();
    if (suffix == ".rubia")
    {
        Q_EMIT sceneRequested(displayPath(file));
        return;
    }
    if (suffix == ".glb" || suffix == ".gltf" || !requestOptions)
    {
        workspace_.import(file);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Import %1").arg(displayPath(file.filename())));
    auto* form = new QFormLayout(&dialog);
    auto* choice = new QComboBox;
    QLineEdit* entry = nullptr;
    const bool shader = suffix == ".hlsl" || suffix == ".slang" || suffix == ".spv";
    if (shader)
    {
        choice->addItems({tr("Vertex"), tr("Fragment")});
        if (displayPath(file.stem()).endsWith(".frag"))
            choice->setCurrentIndex(1);
        form->addRow(tr("Stage"), choice);
        entry = new QLineEdit("main");
        form->addRow(tr("Entry point"), entry);
    }
    else
    {
        choice->addItems({tr("sRGB"), tr("Linear")});
        choice->setEnabled(suffix != ".ktx2");
        form->addRow(tr("Color space"), choice);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    EditorAssetController::ImportOptions options;
    if (shader)
    {
        options.stage =
            choice->currentIndex() ? asset::ShaderStage::Fragment : asset::ShaderStage::Vertex;
        options.entryPoint = entry->text().trimmed().toStdString();
    }
    else if (choice->currentIndex())
        options.colorSpace = asset::TextureColorSpace::Linear;
    workspace_.import(file, scene::kInvalidSceneNodeIndex, std::move(options));
}
} // namespace rubia::editor::qt
