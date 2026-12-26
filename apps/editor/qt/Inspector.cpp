#include "Inspector.hpp"
#include "AssetDialogs.hpp"
#include "MaterialSwatch.hpp"
#include "content/MaterialTools.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <cmath>

namespace rubia::editor::qt
{
namespace
{
class NumberField final : public QDoubleSpinBox
{
public:
    NumberField()
    {
        setButtonSymbols(NoButtons);
        setKeyboardTracking(false);
        setAlignment(Qt::AlignRight);
        setRange(-1e7, 1e7);
        setDecimals(3);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setMinimumWidth(44);
        setFocusPolicy(Qt::StrongFocus);
    }
    void wheelEvent(QWheelEvent* event) override
    {
        if (hasFocus())
            QDoubleSpinBox::wheelEvent(event);
        else
            event->ignore();
    }
};

using Components = std::array<math::Vec3, 3>;
Components components(const math::Mat4& matrix)
{
    math::Vec3 translation, scale, skew;
    math::Quat rotation;
    math::Vec4 perspective;
    if (!math::decompose(matrix, scale, rotation, translation, skew, perspective))
        return {math::Vec3(matrix[3]), math::Vec3(0), math::Vec3(1)};
    return {translation, math::degrees(math::eulerAngles(math::normalize(rotation))), scale};
}

QString parameterText(const asset::MaterialValue& value)
{
    return std::visit(
        [](const auto& x) -> QString
        {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same_v<T, bool>)
                return x ? QObject::tr("On") : QObject::tr("Off");
            else if constexpr (std::is_arithmetic_v<T>)
                return QString::number(x);
            else if constexpr (std::is_same_v<T, math::Mat4>)
                return QObject::tr("4 × 4 matrix");
            else
            {
                QStringList parts;
                for (size_t i = 0; i < sizeof(T) / sizeof(float); ++i)
                    parts << QString::number(x[i], 'g', 4);
                return parts.join("    ");
            }
        },
        value);
}

QString count(size_t value)
{
    return QLocale().toString(qulonglong(value));
}
} // namespace

Inspector::Inspector(Workspace& workspace) : workspace_(workspace)
{
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumWidth(270);
    connect(&workspace_, &Workspace::selectionChanged, this, &Inspector::rebuild);
    connect(&workspace_, &Workspace::contentsChanged, this, &Inspector::rebuild);
    rebuild();
}

void Inspector::heading(Glyph glyph, const QString& name, const QString& type)
{
    auto* block = new QWidget;
    auto* layout = row(block, 10, 10);
    auto* symbol = label({});
    symbol->setPixmap(icon(glyph, "#ee8398").pixmap(27, 27));
    layout->addWidget(symbol);
    auto* column = new QVBoxLayout;
    column->setContentsMargins(0, 8, 0, 8);
    column->setSpacing(1);
    auto* title = label(name, "title");
    title->setObjectName("inspectorTitle");
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title->setToolTip(name);
    column->addWidget(title);
    column->addWidget(label(type, "small"));
    layout->addLayout(column, 1);
    block->setFixedHeight(53);
    form_->addWidget(block);
}

void Inspector::section(const QString& name)
{
    auto* bar = new QWidget;
    bar->setObjectName("strip");
    bar->setFixedHeight(26);
    auto* r = row(bar, 10);
    r->addWidget(label(name.toUpper(), "caption"));
    form_->addSpacing(4);
    form_->addWidget(bar);
    form_->addSpacing(4);
}

void Inspector::field(const QString& key, const QString& value)
{
    auto* line = new QWidget;
    line->setMinimumHeight(23);
    auto* r = row(line, 11);
    r->addWidget(label(key));
    auto* v = label(value, "value");
    v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    v->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    v->setToolTip(value);
    r->addWidget(v, 1);
    form_->addWidget(line);
}

void Inspector::link(const QString& caption, InspectorTarget target)
{
    auto* line = new QWidget;
    auto* r = row(line, 5);
    auto* button = tool(Glyph::Right, caption, caption);
    button->setObjectName("link");
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    r->addWidget(button, 1);
    connect(button, &QToolButton::clicked, this,
            [this, target] { workspace_.select(target, true); });
    form_->addWidget(line);
}

void Inspector::transform(uint32_t index)
{
    section(tr("Local transform"));
    auto* block = new QWidget;
    auto* grid = new QGridLayout(block);
    grid->setContentsMargins(10, 0, 10, 4);
    grid->setSpacing(4);
    const char* colors[] = {"#f4838b", "#8bd6a2", "#82b4ff"};
    const QString keys[] = {tr("Position"), tr("Rotation"), tr("Scale")};
    const auto values = components(workspace_.scene.nodes()[index].localTransform);
    auto* reset = tool(Glyph::Reset, tr("Reset transform"));
    reset->setObjectName("resetTransform");
    reset->setIconSize({13, 13});
    grid->addWidget(reset, 0, 0, Qt::AlignLeft);
    connect(reset, &QToolButton::clicked, this,
            [this, index] { workspace_.transform(index, math::Mat4(1)); });
    for (int axis = 0; axis < 3; ++axis)
    {
        auto* name = label(QString("XYZ")[axis], "title");
        name->setStyleSheet(QString("color:%1").arg(colors[axis]));
        grid->addWidget(name, 0, axis + 1, Qt::AlignCenter);
        grid->setColumnStretch(axis + 1, 1);
    }
    for (int i = 0; i < 3; ++i)
    {
        grid->addWidget(label(keys[i]), i + 1, 0);
        for (int axis = 0; axis < 3; ++axis)
        {
            auto* spin = new NumberField;
            spin->setSingleStep(i == 1 ? 1.0 : 0.1);
            spin->setObjectName(QString("transform%1%2").arg(i).arg(axis));
            spin->setAccessibleName(keys[i] + " " + QString("XYZ")[axis]);
            spin->setToolTip(i == 1 ? tr("Rotation in degrees") : spin->accessibleName());
            spin->setValue(values[i][axis]);
            grid->addWidget(spin, i + 1, axis + 1);
            connect(spin, &QDoubleSpinBox::valueChanged, spin,
                    [this, spin, index, axis, i](double value)
                    {
                        auto matrix = workspace_.scene.nodes().at(index).localTransform;
                        if (i == 0)
                            matrix[3][axis] = float(value);
                        else
                        {
                            auto current = components(matrix);
                            if (i == 2 && std::abs(value) < 0.001)
                            {
                                const QSignalBlocker blocker(spin);
                                spin->setValue(current[i][axis]);
                                return;
                            }
                            current[i][axis] = float(value);
                            matrix = math::fromTrs(current[0],
                                                   math::Quat::fromEuler(math::radians(current[1])),
                                                   current[2]);
                        }
                        workspace_.transform(index, matrix);
                    });
            connect(&workspace_, &Workspace::nodeChanged, spin,
                    [this, spin, index, axis, i](uint32_t changed)
                    {
                        if (changed != index)
                            return;
                        const QSignalBlocker blocker(spin);
                        spin->setValue(
                            components(workspace_.scene.nodes()[index].localTransform)[i][axis]);
                    });
        }
    }
    form_->addWidget(block);
}

void Inspector::model(asset::ModelAssetHandle handle)
{
    const auto& assets = workspace_.content.assets;
    const auto& model = assets.model(handle);
    size_t meshes = 0, vertices = 0, triangles = 0;
    std::vector<asset::MaterialAssetHandle> materials;
    for (const auto& node : model.nodes())
        for (auto id : node.meshes)
        {
            const auto& mesh = assets.mesh(id);
            ++meshes;
            vertices += mesh.vertices().size();
            for (const auto& part : mesh.submeshes())
            {
                triangles += (part.indexed() ? part.indexCount : part.vertexCount) / 3;
                if (part.material &&
                    std::find(materials.begin(), materials.end(), part.material) == materials.end())
                    materials.push_back(part.material);
            }
        }
    section(tr("Geometry"));
    field(tr("Model nodes"), count(model.nodes().size()));
    field(tr("Meshes"), count(meshes));
    field(tr("Vertices"), count(vertices));
    field(tr("Triangles"), count(triangles));
    if (!materials.empty())
        section(tr("Source materials"));
    for (auto id : materials)
        link(text(assets.material(id).name()), id);
}

void Inspector::material(asset::MaterialAssetHandle handle)
{
    const auto& assets = workspace_.content.assets;
    const auto& data = assets.material(handle);
    heading(Glyph::Material, text(data.name()), tr("Material"));
    auto* actions = new QWidget;
    auto* buttons = row(actions, 9);
    auto* edit = tool(Glyph::Material, tr("Edit shared material"), tr("Edit material"));
    edit->setObjectName("editMaterial");
    auto* copy = tool(Glyph::Plus, tr("Create an independent material"), tr("Duplicate"));
    copy->setObjectName("duplicateMaterial");
    buttons->addWidget(edit);
    buttons->addWidget(copy);
    buttons->addStretch();
    connect(edit, &QToolButton::clicked, this,
            [this, handle] { editMaterial(window(), workspace_, handle); });
    connect(copy, &QToolButton::clicked, this,
            [this, handle] { editMaterial(window(), workspace_, handle, true); });
    form_->addWidget(actions);
    section(tr("Surface"));
    const auto& schema = assets.materialTemplate(data.materialTemplate());
    field(tr("Template"), text(schema.name()));
    field(tr("Blending"), data.renderState().alphaClipEnabled ? tr("Alpha clip")
                          : data.renderState().opaque()       ? tr("Opaque")
                                                              : tr("Transparent"));
    field(tr("Double sided"), data.renderState().doubleSided ? tr("Yes") : tr("No"));
    section(tr("Parameters"));
    for (const auto& p : materialFields(assets, data.materialTemplate(), handle).parameters)
        field(materialFieldName(text(p.name)), parameterText(p.value));
    if (!schema.textureSlots().empty())
        section(tr("Texture bindings"));
    if (std::any_of(data.textures().begin(), data.textures().end(),
                    [this](auto h) { return workspace_.content.imports.textures.contains(h); }))
    {
        auto* reimport =
            tool(Glyph::Reload, tr("Reimport each linked source once"), tr("Reimport textures"));
        reimport->setObjectName("reimportTextures");
        connect(reimport, &QToolButton::clicked, this,
                [this, handle] { workspace_.reimportTextures(handle); });
        form_->addWidget(reimport, 0, Qt::AlignLeft);
    }
    for (const auto& slot : schema.textureSlots())
    {
        const auto id = data.textures().at(slot.slot);
        if (assets.contains(id))
            link(materialFieldName(text(slot.name)) + "   /   " + text(assets.texture(id).name()),
                 id);
        else
            field(text(slot.name), tr("Unassigned"));
    }
}

void Inspector::texture(asset::TextureAssetHandle handle)
{
    const auto& data = workspace_.content.assets.texture(handle);
    heading(Glyph::Texture, text(data.name()), tr("Texture"));
    if (data.format() == asset::TextureFormat::RGBA8UNorm)
    {
        QImage img(reinterpret_cast<const uchar*>(data.payload().data()), int(data.width()),
                   int(data.height()), QImage::Format_RGBA8888);
        auto* preview = new QLabel;
        preview->setAlignment(Qt::AlignCenter);
        preview->setPixmap(QPixmap::fromImage(
            img.scaled(226, 176, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        form_->addWidget(preview);
    }
    section(tr("Image"));
    field(tr("Format"), QString::fromLatin1(asset::textureFormatName(data.format())));
    field(tr("Dimensions"), QString("%1 × %2").arg(data.width()).arg(data.height()));
    field(tr("Color space"),
          data.colorSpace() == asset::TextureColorSpace::Srgb ? "sRGB" : tr("Linear"));
    field(tr("Mip levels"), count(std::max<size_t>(1, data.mipLevels().size())));
    field(tr("Payload"), QLocale().formattedDataSize(qint64(data.payload().size())));
    section(tr("Import"));
    if (const auto* record = workspace_.content.imports.textures.find(handle))
    {
        field(tr("Source"), displayPath(record->sourcePath.filename()));
        if (record->embeddedImage)
            field(tr("Embedded image"), count(*record->embeddedImage + 1));
        field(tr("Reimports"), count(record->revision));
        auto* line = new QWidget;
        auto* buttons = row(line, 9);
        auto* run = tool(Glyph::Reload, displayPath(record->sourcePath), tr("Reimport"));
        auto* settings = tool(Glyph::Inspect, tr("Adjust encoding and mipmaps"), tr("Settings…"));
        run->setObjectName("reimportTexture");
        settings->setObjectName("textureSettings");
        buttons->addWidget(run);
        buttons->addWidget(settings);
        buttons->addStretch();
        connect(run, &QToolButton::clicked, this,
                [this, handle, options = record->settings]
                {
                    if (!workspace_.reimport(handle, options))
                        workspace_.report(tr("Texture is already queued."));
                });
        connect(settings, &QToolButton::clicked, this,
                [this, handle] { editTexture(window(), workspace_, handle); });
        form_->addWidget(line);
        if (!record->lastError.empty())
        {
            auto* error = label(text(record->lastError), "accent");
            error->setWordWrap(true);
            error->setMargin(9);
            form_->addWidget(error);
        }
    }
    else
        field(tr("Source"), tr("Built-in"));
}

void Inspector::node(uint32_t index)
{
    const auto& item = workspace_.scene.nodes().at(index);
    heading(Glyph::Cube, text(item.name), tr("Scene instance   /   %1").arg(index + 1));
    transform(index);
    if (!item.model)
        return;
    const auto& assets = workspace_.content.assets;
    section(tr("Model"));
    link(text(assets.model(item.model).name()), item.model);
    auto* line = new QWidget;
    auto* r = row(line, 10);
    r->addWidget(label(tr("Material")));
    auto* combo = new QComboBox;
    combo->setObjectName("instanceMaterial");
    combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    combo->addItem(tr("From model"));
    std::vector<asset::MaterialAssetHandle> handles{{}};
    for (auto handle : assets.materialHandles())
    {
        if (handle == workspace_.content.gridMaterial)
            continue;
        combo->addItem(text(assets.material(handle).name()));
        handles.push_back(handle);
        if (handle == item.materialOverride)
            combo->setCurrentIndex(combo->count() - 1);
    }
    connect(combo, &QComboBox::activated, this, [this, index, handles](int choice)
            { workspace_.controller.assignMaterial(index, handles.at(choice)); });
    r->addWidget(combo, 1);
    if (item.materialOverride)
    {
        auto* edit = tool(Glyph::Material, tr("Edit shared material"));
        r->addWidget(edit);
        connect(edit, &QToolButton::clicked, this,
                [this, h = item.materialOverride] { editMaterial(window(), workspace_, h); });
    }
    form_->addWidget(line);
    model(item.model);
}

void Inspector::rebuild()
{
    if (auto* old = takeWidget())
        old->deleteLater();
    auto* panel = new QWidget;
    panel->setObjectName("inspector");
    form_ = new QVBoxLayout(panel);
    form_->setContentsMargins(0, 0, 0, 8);
    form_->setSpacing(0);
    const auto& target = workspace_.selection.target();
    const auto& assets = workspace_.content.assets;
    if (auto* selected = std::get_if<SceneNodeTarget>(&target))
        node(selected->nodeIndex);
    else if (auto* node = std::get_if<ModelNodeTarget>(&target))
    {
        const auto& model = assets.model(node->model);
        const auto& data = model.nodes().at(node->nodeIndex);
        heading(Glyph::Mesh,
                data.name.empty() ? tr("Node %1").arg(node->nodeIndex + 1) : text(data.name),
                tr("Model node   /   %1").arg(node->nodeIndex + 1));
        section(tr("Local transform"));
        const auto parts = components(data.localTransform);
        const QString keys[] = {tr("Position"), tr("Rotation"), tr("Scale")};
        for (int i = 0; i < 3; ++i)
            field(keys[i], QString("%1    %2    %3")
                               .arg(parts[i].x, 0, 'f', 3)
                               .arg(parts[i].y, 0, 'f', 3)
                               .arg(parts[i].z, 0, 'f', 3));
        section(tr("Model"));
        if (node->sceneNodeIndex)
            link(tr("Edit scene instance"), SceneNodeTarget{*node->sceneNodeIndex});
        link(text(model.name()), node->model);
        section(tr("Meshes"));
        if (data.meshes.empty())
            field(tr("Meshes"), "0");
        for (const auto mesh : data.meshes)
            link(text(assets.mesh(mesh).name()), mesh);
    }
    else if (auto* id = std::get_if<asset::MeshAssetHandle>(&target))
    {
        const auto& mesh = assets.mesh(*id);
        heading(Glyph::Mesh, text(mesh.name()), tr("Mesh"));
        section(tr("Geometry"));
        field(tr("Vertices"), count(mesh.vertices().size()));
        field(tr("Indices"), count(mesh.indices().size()));
        field(tr("Submeshes"), count(mesh.submeshes().size()));
        section(tr("Materials"));
        for (const auto& part : mesh.submeshes())
            if (part.material)
                link(text(assets.material(part.material).name()), part.material);
    }
    else if (auto* id = std::get_if<asset::ModelAssetHandle>(&target))
    {
        heading(Glyph::Cube, text(assets.model(*id).name()), tr("Model asset"));
        model(*id);
    }
    else if (auto* id = std::get_if<asset::MaterialAssetHandle>(&target))
        material(*id);
    else if (auto* id = std::get_if<asset::TextureAssetHandle>(&target))
        texture(*id);
    else
    {
        heading(Glyph::Scene, text(workspace_.scene.name()), tr("Scene overview"));
        section(tr("Contents"));
        field(tr("Instances"), count(workspace_.scene.nodes().size()));
        field(tr("Models"), count(assets.modelHandles().size()));
        field(tr("Materials"),
              count(assets.materialHandles().size() - (workspace_.content.gridMaterial ? 1 : 0)));
        field(tr("Textures"), count(assets.textureHandles().size()));
        section(tr("Viewport controls"));
        field(tr("Orbit"), tr("Left drag"));
        field(tr("Pan"), tr("Right / middle drag"));
        field(tr("Zoom"), tr("Scroll"));
        field(tr("Frame scene"), "F");
        field(tr("Grid"), "G");
    }
    form_->addStretch(1);
    setWidget(panel);
}
} // namespace rubia::editor::qt
