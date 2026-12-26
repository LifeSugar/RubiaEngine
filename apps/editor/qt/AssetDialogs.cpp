#include "AssetDialogs.hpp"
#include "MaterialSwatch.hpp"
#include "Theme.hpp"
#include "Workspace.hpp"
#include "content/MaterialTools.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <limits>
#include <type_traits>
#include <cmath>

namespace rubia::editor::qt
{
namespace
{
using namespace asset;
using namespace importer::texture;
QString tr(const char* s)
{
    return QObject::tr(s);
}

// Prevent scrolling a long material from silently changing parameters.
template <class T> class Field final : public T
{
public:
    Field() { this->setFocusPolicy(Qt::StrongFocus); }
    void wheelEvent(QWheelEvent* e) override
    {
        if (this->hasFocus())
            T::wheelEvent(e);
        else
            e->ignore();
    }
};

QFormLayout* form()
{
    auto* layout = new QFormLayout;
    layout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->setHorizontalSpacing(14);
    layout->setVerticalSpacing(5);
    layout->setContentsMargins(0, 0, 0, 0);
    return layout;
}

void section(QFormLayout* form, const QString& title)
{
    auto* line = new QWidget;
    line->setObjectName("strip");
    auto* layout = row(line, 0);
    layout->setContentsMargins(7, 5, 7, 5);
    layout->addWidget(label(title.toUpper(), "caption"));
    form->addRow(line);
}

class AssetDialog final : public QDialog
{
public:
    AssetDialog(QWidget* parent, Glyph glyph, const QString& title, const QString& detail,
                const QString& action)
        : QDialog(parent)
    {
        setWindowTitle(title);
        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(14, 12, 14, 12);
        outer->setSpacing(10);
        auto* top = new QHBoxLayout;
        auto* iconLabel = label({});
        iconLabel->setPixmap(icon(glyph, "#fb8e9e").pixmap(24, 24));
        top->addWidget(iconLabel);
        top->addWidget(label(title, "brand"));
        auto* desc = label(detail);
        desc->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        desc->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        desc->setToolTip(detail);
        top->addWidget(desc, 1);
        outer->addLayout(top);
        auto* area = new QScrollArea;
        area->setWidgetResizable(true);
        auto* body = new QWidget;
        columns = row(body, 0, 14);
        columns->setAlignment(Qt::AlignTop);
        columns->setContentsMargins(0, 0, 4, 0);
        area->setWidget(body);
        outer->addWidget(area, 1);
        error = label({}, "accent");
        error->setWordWrap(true);
        error->hide();
        outer->addWidget(error);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        save = buttons->button(QDialogButtonBox::Ok);
        save->setText(action);
        save->setObjectName("applyAsset");
        save->setDefault(true);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        outer->addWidget(buttons);
    }

    void showError(const QString& reason)
    {
        error->setText(reason);
        error->show();
    }

    int run(int width, int height)
    {
        resize(
            QSize(width, height).boundedTo(screen()->availableGeometry().size() - QSize(40, 80)));
        return exec();
    }

    QHBoxLayout* columns;
    QLabel* error;
    QPushButton* save;
};

QComboBox* choices(const QStringList& labels, int current)
{
    auto* combo = new Field<QComboBox>;
    combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    combo->setMinimumWidth(98);
    combo->addItems(labels);
    combo->setCurrentIndex(current);
    return combo;
}
QCheckBox* toggle(bool value, const QString& title = {})
{
    auto* box = new QCheckBox(title);
    box->setChecked(value);
    return box;
}
QDoubleSpinBox* number(double value, double min, double max, int precision = 0)
{
    auto* field = new Field<QDoubleSpinBox>;
    field->setButtonSymbols(QAbstractSpinBox::NoButtons);
    field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    field->setMinimumWidth(50);
    field->setAlignment(Qt::AlignRight);
    field->setDecimals(precision);
    field->setRange(min, max);
    field->setSingleStep(precision ? 0.01 : 1);
    field->setValue(value);
    return field;
}

QWidget* vectorField(const QString& key, float* data, int count)
{
    auto* block = new QWidget;
    auto* layout = new QGridLayout(block);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(3);
    QList<QDoubleSpinBox*> fields;
    for (int i = 0; i < count; ++i)
    {
        const auto index = count == 16 ? (i % 4) * 4 + i / 4 : i;
        auto* field = number(data[index], -1e10, 1e10, 4);
        field->setObjectName(key + QString::number(index));
        field->setAccessibleName(key + " " + QString::number(index));
        layout->addWidget(field, i / 4, i % 4);
        fields.push_back(field);
        QObject::connect(field, &QDoubleSpinBox::valueChanged, block,
                         [=](double v) { data[index] = float(v); });
    }
    if ((count == 3 || count == 4) && (key.contains("color", Qt::CaseInsensitive) ||
                                       key.contains("emissive", Qt::CaseInsensitive) ||
                                       key.contains("tint", Qt::CaseInsensitive)))
    {
        auto* swatch = new QPushButton;
        swatch->setAutoDefault(false);
        swatch->setFixedSize(27, 23);
        swatch->setToolTip(tr("Pick color"));
        layout->addWidget(swatch, 0, count);
        const auto color = [data]
        {
            auto toSRGB = [](float v)
            {
                return std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f);
            };
            return QColor::fromRgbF(toSRGB(data[0]), toSRGB(data[1]), toSRGB(data[2]));
        };
        const auto paint = [=]
        {
            swatch->setStyleSheet("background:" + color().name() + ";");
        };
        for (auto* field : fields)
            QObject::connect(field, &QDoubleSpinBox::valueChanged, swatch, paint);
        paint();
        QObject::connect(swatch, &QPushButton::clicked, block,
                         [=]
                         {
                             const auto picked =
                                 QColorDialog::getColor(color(), block, tr("Pick color"));
                             if (!picked.isValid())
                                 return;
                             fields[0]->setValue(std::pow(picked.redF(), 2.2));
                             fields[1]->setValue(std::pow(picked.greenF(), 2.2));
                             fields[2]->setValue(std::pow(picked.blueF(), 2.2));
                         });
    }
    return block;
}

QWidget* parameterField(const QString& key, MaterialValue& value)
{
    auto* widget = std::visit(
        [&](auto& item) -> QWidget*
        {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, bool>)
            {
                auto* check = toggle(item);
                QObject::connect(check, &QCheckBox::toggled, check, [&item](bool v) { item = v; });
                return check;
            }
            else if constexpr (std::is_arithmetic_v<T>)
            {
                const bool unit =
                    (key == "roughnessFactor" || key == "metallicFactor") && item >= 0 && item <= 1;
                auto* field =
                    number(item, unit ? 0 : std::numeric_limits<T>::lowest(),
                           unit ? 1 : std::numeric_limits<T>::max(), std::is_integral_v<T> ? 0 : 4);
                field->setObjectName(key);
                QObject::connect(field, &QDoubleSpinBox::valueChanged, field,
                                 [&item](double v) { item = T(v); });
                if (!unit)
                    return field;
                auto* block = new QWidget;
                auto* layout = row(block, 0, 8);
                auto* slider = new Field<QSlider>;
                slider->setOrientation(Qt::Horizontal);
                slider->setRange(0, 10000);
                slider->setValue(qRound(item * 10000.0));
                QObject::connect(slider, &QSlider::valueChanged, field,
                                 [field](int v) { field->setValue(v / 10000.0); });
                QObject::connect(field, &QDoubleSpinBox::valueChanged, slider,
                                 [slider](double v) { slider->setValue(qRound(v * 10000)); });
                layout->addWidget(slider, 1);
                field->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
                field->setFixedWidth(68);
                layout->addWidget(field);
                return block;
            }
            else
                return vectorField(key, item.data(), sizeof(T) / sizeof(float));
        },
        value);
    widget->setToolTip(key);
    widget->setAccessibleName(key);
    return widget;
}

void materialForm(QWidget* parent, Workspace& workspace, MaterialAsset::CreateInfo info,
                  MaterialAssetHandle existing)
{
    auto& assets = workspace.content.assets;
    AssetDialog dialog(parent, Glyph::Material, existing ? tr("Edit material") : tr("New material"),
                       text(assets.materialTemplate(info.materialTemplate).name()),
                       existing ? tr("Apply changes") : tr("Create material"));
    dialog.setObjectName("materialEditor");
    auto* fields = form();
    auto* state = form();
    dialog.columns->addLayout(fields, 5);
    dialog.columns->addLayout(state, 3);
    auto* name = new QLineEdit(text(info.name));
    name->setObjectName("materialName");
    fields->addRow(label(tr("Name")), name);
    section(fields, tr("Parameters"));
    for (auto& p : info.parameters)
    {
        const auto key = text(p.name);
        fields->addRow(label(materialFieldName(key)), parameterField(key, p.value));
    }

    if (!info.textures.empty())
        section(fields, tr("Texture bindings"));
    const auto textures = assets.textureHandles();
    for (auto& slot : info.textures)
    {
        auto* combo = choices({}, -1);
        combo->setObjectName(text(slot.name));
        combo->addItem(tr("Unassigned"));
        for (auto h : textures)
        {
            const auto& t = assets.texture(h);
            const auto title = text(t.name());
            combo->addItem(title);
            combo->setItemData(
                combo->count() - 1,
                QString("%1   ·   %2 × %3").arg(title).arg(t.width()).arg(t.height()),
                Qt::ToolTipRole);
            if (h == slot.texture)
                combo->setCurrentIndex(combo->count() - 1);
        }
        QObject::connect(combo, &QComboBox::currentIndexChanged, combo, [&slot, &textures](int i)
                         { slot.texture = i > 0 ? textures.at(i - 1) : TextureAssetHandle{}; });
        fields->addRow(label(materialFieldName(text(slot.name))), combo);
    }

    if (info.materialTemplate == workspace.content.defaults.materialTemplate)
    {
        auto* preview = label({});
        preview->setAlignment(Qt::AlignCenter);
        preview->setToolTip(
            tr("Approximate PBR color, metal and roughness. Compressed maps are omitted."));
        preview->setFixedHeight(107);
        state->addRow(preview);
        auto redraw = [preview, &assets, &info]
        {
            const auto scale = preview->devicePixelRatioF();
            auto image = materialSwatch(assets, info, qRound(99 * scale));
            image.setDevicePixelRatio(scale);
            preview->setPixmap(image);
        };
        for (auto* field : dialog.findChildren<QDoubleSpinBox*>())
            QObject::connect(field, &QDoubleSpinBox::valueChanged, preview, redraw);
        for (auto* field : dialog.findChildren<QComboBox*>())
            QObject::connect(field, &QComboBox::currentIndexChanged, preview, redraw);
        redraw();
    }
    auto& render = info.renderState;
    section(state, tr("Surface"));
    auto* mode = choices({tr("Opaque"), tr("Alpha clip"), tr("Transparent")},
                         render.transparent() ? 2 : int(render.alphaClipEnabled));
    mode->setObjectName("surfaceMode");
    auto* threshold = number(render.alphaClipThreshold, 0, 1, 3);
    auto* sided = toggle(render.doubleSided, tr("Double sided"));
    threshold->setEnabled(render.alphaClipEnabled);
    state->addRow(label(tr("Mode")), mode);
    state->addRow(label(tr("Cutoff")), threshold);
    state->addRow(QString(), sided);
    section(state, tr("Depth"));
    auto* test = toggle(render.depth.testEnabled, tr("Test depth"));
    auto* write = toggle(render.depth.writeEnabled, tr("Write depth"));
    auto* compare = choices({tr("Never"), tr("Less"), tr("Equal"), tr("Less or equal"),
                             tr("Greater"), tr("Not equal"), tr("Greater or equal"), tr("Always")},
                            int(render.depth.compare));
    state->addRow(label(tr("Compare")), compare);
    state->addRow(QString(), test);
    state->addRow(QString(), write);
    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog,
                     [=](int i)
                     {
                         threshold->setEnabled(i == 1);
                         write->setChecked(i != 2);
                     });
    if (existing)
    {
        auto* note = label(tr("Changes apply to every instance using this material."), "small");
        note->setWordWrap(true);
        state->addRow(note);
    }
    QObject::connect(dialog.save, &QPushButton::clicked, &dialog,
                     [&]
                     {
                         info.name = name->text().trimmed().toStdString();
                         if (info.name.empty())
                             return dialog.showError(tr("Enter a material name."));
                         render.surfaceType = mode->currentIndex() == 2
                                                  ? MaterialSurfaceType::Transparent
                                                  : MaterialSurfaceType::Opaque;
                         render.alphaClipEnabled = mode->currentIndex() == 1;
                         render.alphaClipThreshold = float(threshold->value());
                         render.doubleSided = sided->isChecked();
                         render.depth = {test->isChecked(), write->isChecked(),
                                         DepthCompare(compare->currentIndex())};
                         const auto report = assets.validateMaterial(info);
                         if (!report.valid())
                             return dialog.showError(text(report.toString()));
                         dialog.accept();
                     });
    if (dialog.run(728, 474) != QDialog::Accepted)
        return;
    if (existing)
        workspace.controller.updateMaterial(existing, std::move(info));
    else
        workspace.controller.createMaterial(std::move(info));
}
} // namespace

void editMaterial(QWidget* parent, Workspace& workspace, asset::MaterialAssetHandle source,
                  bool duplicate)
{
    if (!workspace.loaded() || workspace.loading())
        return;
    const auto& c = workspace.content;
    auto handle = source ? source : c.defaults.defaultMaterial;
    auto info = materialFields(c.assets, c.assets.material(handle).materialTemplate(), handle);
    if (!source)
        info.name = "Material";
    else if (duplicate)
        info.name += " Copy";
    materialForm(parent, workspace, std::move(info),
                 duplicate ? asset::MaterialAssetHandle{} : source);
}

// Reflect the pair first so we can offer real sampler bindings, including
// shaders whose image and sampler names don't share a prefix.
void createShaderMaterial(QWidget* parent, Workspace& workspace)
{
    if (!workspace.loaded() || workspace.loading())
        return;
    const auto& c = workspace.content;
    auto& assets = workspace.content.assets;
    AssetDialog dialog(parent, Glyph::Code, tr("Shader material"), tr("Set 1"),
                       tr("Reflect shaders"));
    auto* layout = form();
    dialog.columns->addLayout(layout);
    auto* vertex = choices({}, 0);
    auto* fragment = choices({}, 0);
    vertex->setObjectName("vertexShader");
    fragment->setObjectName("fragmentShader");
    const auto handles = assets.shaderHandles();
    for (size_t i = 0; i < handles.size(); ++i)
    {
        auto handle = handles[i];
        if (handle != c.defaults.pbrVertexShader && handle != c.defaults.pbrFragmentShader &&
            std::none_of(c.imports.sources.begin(), c.imports.sources.end(),
                         [handle](const auto& s) { return s.root == AnyAssetHandle(handle); }))
            continue;
        const auto& shader = assets.shader(handle);
        auto* box = shader.stage() == ShaderStage::Vertex ? vertex : fragment;
        box->addItem(text(shader.name()) + "   /   " + text(shader.entryPoint()), int(i));
    }
    layout->addRow(label(tr("Vertex")), vertex);
    layout->addRow(label(tr("Fragment")), fragment);
    auto* tip =
        label(tr("Import a shader for each stage and select its entry point in the import dialog."),
              "small");
    tip->setWordWrap(true);
    layout->addRow(tip);
    MaterialTemplateAsset::CreateInfo info;
    info.name = "Shader material";
    MaterialTemplateAssetHandle schema;
    QObject::connect(
        dialog.save, &QPushButton::clicked, &dialog,
        [&]
        {
            try
            {
                if (!info.program)
                {
                    auto vs = handles.at(vertex->currentData().toInt());
                    auto fs = handles.at(fragment->currentData().toInt());
                    info.program = assets.createShaderProgram({info.name, {vs, fs}});
                    const auto& program = assets.shaderProgram(info.program);
                    info.textureSlots = suggestSamplers(program);
                    vertex->setEnabled(false);
                    fragment->setEnabled(false);
                    dialog.error->hide();
                    if (!info.textureSlots.empty())
                    {
                        section(layout, tr("Texture / sampler pairs"));
                        QStringList names{tr("Choose sampler")};
                        for (const auto& binding : program.interface().bindings)
                            if (binding.set == 1 && binding.type == ShaderResourceType::Sampler &&
                                !binding.names.empty())
                                names << text(binding.names.front());
                        for (auto& slot : info.textureSlots)
                        {
                            auto* box = choices(
                                names, std::max(0, int(names.indexOf(text(slot.samplerResource)))));
                            layout->addRow(label(text(slot.name)), box);
                            QObject::connect(box, &QComboBox::currentIndexChanged, box,
                                             [&slot, box](int i)
                                             {
                                                 slot.samplerResource =
                                                     i ? box->currentText().toStdString() : "";
                                             });
                        }
                        dialog.save->setText(tr("Set parameters"));
                        return;
                    }
                }
                schema = assets.createMaterialTemplate(info);
                dialog.accept();
            }
            catch (const std::exception& error)
            {
                dialog.showError(text(error.what()));
            }
        });
    if (dialog.run(490, 306) != QDialog::Accepted)
        return;
    materialForm(parent, workspace, materialFields(assets, schema), {});
}

void editTexture(QWidget* parent, Workspace& workspace, asset::TextureAssetHandle texture)
{
    const auto* record = workspace.content.imports.textures.find(texture);
    if (!record || record->reimporting || workspace.loading())
        return;
    const auto path = displayPath(record->sourcePath);
    const bool ktx = path.endsWith(".ktx2", Qt::CaseInsensitive);
    auto settings = record->settings;
    auto& b = settings.basis;
    const auto& data = workspace.content.assets.texture(texture);
    AssetDialog dialog(parent, Glyph::Texture, tr("Texture import"), QFileInfo(path).fileName(),
                       tr("Reimport"));
    dialog.setObjectName("textureEditor");
    auto* left = form();
    auto* right = form();
    dialog.columns->addLayout(left, 1);
    dialog.columns->addLayout(right, 1);
    section(left, tr("Source"));
    auto* filename = label(QFileInfo(path).fileName(), "title");
    filename->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    filename->setToolTip(path);
    left->addRow(filename);
    const auto levels = data.mipLevels().size();
    left->addRow(label(tr("%1 × %2   ·   %3   ·   %4")
                           .arg(data.width())
                           .arg(data.height())
                           .arg(levels < 2 ? tr("1 level") : tr("%1 mip levels").arg(levels))
                           .arg(QLocale().formattedDataSize(qint64(data.payload().size()))),
                       "small"));

    if (data.format() == TextureFormat::RGBA8UNorm)
    {
        QImage pixels(reinterpret_cast<const uchar*>(data.payload().data()), int(data.width()),
                      int(data.height()), QImage::Format_RGBA8888);
        auto* preview = label({});
        preview->setAlignment(Qt::AlignCenter);
        const auto scale = preview->devicePixelRatioF();
        auto image = QPixmap::fromImage(
            pixels.scaled(QSize(240, 100) * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        image.setDevicePixelRatio(scale);
        preview->setPixmap(image);
        left->addRow(preview);
    }
    const auto sourceRows = left->rowCount();
    auto* space = choices({tr("Linear"), "sRGB"}, int(settings.colorSpace));
    auto* normal = toggle(b.normalMap, tr("Normal map"));
    auto* mips = toggle(settings.generateMipmaps, tr("Generate mipmaps"));
    mips->setObjectName("generateMipmaps");
    auto* filter =
        choices({"Box", "Triangle", "Cubic B-spline", "Catmull-Rom", "Mitchell", "Point"},
                int(settings.mipFilter));
    auto* edges = choices({"Clamp", "Reflect", "Wrap", "Zero"}, int(settings.mipEdgeMode));
    auto* swizzle = new QLineEdit(text(b.inputSwizzle));
    swizzle->setPlaceholderText("rgba");
    swizzle->setMaxLength(4);
    section(left, tr("Image"));
    left->addRow(label(tr("Transfer")), space);
    left->addRow(label(tr("Swizzle")), swizzle);
    left->addRow(QString(), normal);
    section(left, tr("Mip chain"));
    left->addRow(QString(), mips);
    left->addRow(label(tr("Filter")), filter);
    left->addRow(label(tr("Edges")), edges);

    auto* encoding = choices({tr("Uncompressed"), "ETC1S", "UASTC"}, int(b.encoding));
    encoding->setObjectName("encoding");
    auto* threads = number(b.threadCount, 1, 64);
    auto* level = number(b.etc1sCompressionLevel, 0, 6);
    auto* quality = number(b.etc1sQualityLevel, 1, 255);
    auto* uastc = number(b.uastcQualityLevel, 0, 4);
    auto* rdo = toggle(b.uastcRdo, tr("Rate distortion"));
    auto* scalar = number(b.uastcRdoQualityScalar, 0.001, 50, 3);
    auto* dictionary = number(b.uastcRdoDictionarySize, 64, 65536);
    auto* zstd = number(settings.zstdLevel, 0, 22);
    section(right, tr("KTX2 encoding"));
    right->addRow(label(tr("Payload")), encoding);
    right->addRow(label(tr("Threads")), threads);
    right->addRow(label(tr("Level")), level);
    right->addRow(label(tr("Quality")), quality);
    right->addRow(label(tr("Quality")), uastc);
    right->addRow(QString(), rdo);
    right->addRow(label(tr("RDO scalar")), scalar);
    right->addRow(label(tr("Dictionary")), dictionary);
    right->addRow(label(tr("Zstd level")), zstd);

    section(right, tr("Runtime transcode"));
    auto* format = choices({}, 0);
    for (const auto& pair : {std::pair{"BC1  RGB", TextureFormat::BC1RGBUNorm},
                             {"BC3  RGBA", TextureFormat::BC3UNorm},
                             {"BC4  R", TextureFormat::BC4UNorm},
                             {"BC5  RG", TextureFormat::BC5UNorm},
                             {"BC7  RGBA", TextureFormat::BC7UNorm}})
        format->addItem(pair.first, int(pair.second));
    format->setCurrentIndex(format->findData(int(settings.transcodeFormat)));
    auto* high = toggle(settings.highQualityTranscode, tr("High quality"));
    right->addRow(label(tr("Format")), format);
    right->addRow(QString(), high);
    auto* note = label(ktx ? tr("KTX2 keeps its existing encoding and mip chain. Transcoding "
                                "applies to Basis payloads.")
                           : tr("Rebuilds the cached texture. The source file stays unchanged."),
                       "small");
    note->setWordWrap(true);
    right->addRow(note);
    for (int i = sourceRows; i < left->rowCount(); ++i)
        left->setRowVisible(i, !ktx);
    if (ktx)
        for (int i = 0; i < 10; ++i)
            right->setRowVisible(i, false);
    auto refresh = [=]
    {
        filter->setEnabled(mips->isChecked());
        edges->setEnabled(mips->isChecked());
        const auto mode = encoding->currentIndex();
        right->setRowVisible(level, !ktx && mode == 1);
        right->setRowVisible(quality, !ktx && mode == 1);
        right->setRowVisible(uastc, !ktx && mode == 2);
        right->setRowVisible(rdo, !ktx && mode == 2);
        right->setRowVisible(scalar, !ktx && mode == 2 && rdo->isChecked());
        right->setRowVisible(dictionary, !ktx && mode == 2 && rdo->isChecked());
        threads->setEnabled(mode != 0);
        swizzle->setEnabled(mode != 0);
        zstd->setEnabled(mode != 1);
        format->setEnabled(ktx || mode != 0);
        high->setEnabled(ktx || mode != 0);
    };
    QObject::connect(mips, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(encoding, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(rdo, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(normal, &QCheckBox::toggled, &dialog,
                     [=](bool on)
                     {
                         if (on)
                         {
                             space->setCurrentIndex(int(TextureColorSpace::Linear));
                             format->setCurrentIndex(
                                 format->findData(int(TextureFormat::BC5UNorm)));
                         }
                     });
    refresh();
    QObject::connect(dialog.save, &QPushButton::clicked, &dialog,
                     [&]
                     {
                         b.inputSwizzle = swizzle->text().toLower().toStdString();
                         if (!b.inputSwizzle.empty() &&
                             (b.inputSwizzle.size() != 4 ||
                              b.inputSwizzle.find_first_not_of("rgba01") != std::string::npos))
                             return dialog.showError(
                                 tr("Use four channels from rgba01 or leave Swizzle empty."));
                         b.normalMap = normal->isChecked();
                         b.encoding = KtxPayloadEncoding(encoding->currentIndex());
                         b.threadCount = uint32_t(threads->value());
                         b.etc1sCompressionLevel = uint32_t(level->value());
                         b.etc1sQualityLevel = uint32_t(quality->value());
                         b.uastcQualityLevel = uint32_t(uastc->value());
                         b.uastcRdo = rdo->isChecked();
                         b.uastcRdoQualityScalar = float(scalar->value());
                         b.uastcRdoDictionarySize = uint32_t(dictionary->value());
                         settings.zstdLevel = zstd->isEnabled() ? uint32_t(zstd->value()) : 0;
                         settings.colorSpace = TextureColorSpace(space->currentIndex());
                         settings.generateMipmaps = mips->isChecked();
                         settings.mipFilter = TextureMipFilter(filter->currentIndex());
                         settings.mipEdgeMode = TextureMipEdgeMode(edges->currentIndex());
                         settings.transcodeFormat = TextureFormat(format->currentData().toInt());
                         settings.highQualityTranscode = high->isChecked();
                         if (!workspace.reimport(texture, settings))
                             return dialog.showError(tr("Texture is already queued."));
                         dialog.accept();
                     });
    dialog.run(594, ktx ? 288 : 498);
}
} // namespace rubia::editor::qt
