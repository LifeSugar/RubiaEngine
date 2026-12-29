#include "SceneFile.hpp"
#include "content/MaterialTools.hpp"
#include "render/SceneRenderExtractor.hpp"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <cmath>
#include <set>
#include <limits>
#include <type_traits>

namespace rubia::editor::qt
{
namespace
{
using namespace asset;
using namespace importer::texture;

void require(bool ok, const QString& message)
{
    if (!ok)
        throw std::runtime_error(message.toStdString());
}

double number(QJsonValue value)
{
    const auto n = value.toDouble(NAN);
    require(std::isfinite(n) && std::abs(n) <= std::numeric_limits<float>::max(), "Invalid number");
    return n;
}
qint64 integer(QJsonValue value, qint64 low, qint64 high)
{
    const auto n = number(value);
    require(n >= low && n <= high && std::floor(n) == n, "Invalid integer or option");
    return qint64(n);
}
bool flag(QJsonValue value)
{
    require(value.isBool(), "Expected a boolean");
    return value.toBool();
}
QString string(QJsonValue value)
{
    require(value.isString() && !value.toString().contains(QChar::Null), "Expected a string");
    return value.toString();
}
QJsonArray array(QJsonValue value)
{
    require(value.isArray(), "Expected an array");
    return value.toArray();
}

QJsonValue encode(const MaterialValue& value)
{
    return std::visit(
        [](auto v) -> QJsonValue
        {
            using T = decltype(v);
            if constexpr (std::is_same_v<T, bool>)
                return v;
            else if constexpr (std::is_arithmetic_v<T>)
                return number(double(v));
            else
            {
                QJsonArray values;
                for (size_t i = 0; i < sizeof(T) / sizeof(float); ++i)
                    values.append(number(v.data()[i]));
                return values;
            }
        },
        value);
}

template <class T> void decode(QJsonValue value, T& result)
{
    if constexpr (std::is_same_v<T, bool>)
        result = flag(value);
    else if constexpr (std::is_integral_v<T>)
        result = T(integer(value, std::numeric_limits<T>::min(), std::numeric_limits<T>::max()));
    else if constexpr (std::is_floating_point_v<T>)
        result = T(number(value));
    else
    {
        auto values = array(value);
        require(values.size() == sizeof(T) / sizeof(float), "Invalid vector or matrix");
        for (qsizetype i = 0; i < values.size(); ++i)
            result.data()[i] = float(number(values.at(i)));
    }
}

// Entries use file-local IDs, independent of allocation order in either editor.
struct References
{
    std::vector<std::pair<QString, AnyAssetHandle>> entries;
    explicit References(const Content& content)
    {
        const auto& d = content.defaults;
        entries = {{"white", d.defaultTexture},        {"data", d.defaultDataTexture},
                   {"normal", d.defaultNormalTexture}, {"pbrVS", d.pbrVertexShader},
                   {"pbrFS", d.pbrFragmentShader},     {"default", d.defaultMaterial}};
        if (content.cube)
            entries.emplace_back("cube", content.cube);
        int index = 0;
        for (const auto& source : content.imports.sources)
        {
            const auto name = QString("source%1").arg(index++);
            entries.emplace_back(name, source.root);
            int n = 0;
            for (auto h : source.textures)
                entries.emplace_back(name + "/texture" + QString::number(n++), h);
            n = 0;
            for (auto h : source.materials)
                entries.emplace_back(name + "/material" + QString::number(n++), h);
        }
    }

    QString find(AnyAssetHandle handle) const
    {
        for (const auto& entry : entries)
            if (entry.second == handle)
                return entry.first;
        return {};
    }
    template <class Handle> QString id(Handle handle) const
    {
        if (!handle)
            return {};
        const auto result = find(handle);
        require(!result.isEmpty(), "Cannot save a resource without an import source");
        return result;
    }
    template <class Handle> Handle get(QJsonValue value, bool optional = false) const
    {
        const auto key = string(value);
        if (key.isEmpty() && optional)
            return {};
        for (const auto& entry : entries)
            if (entry.first == key)
                if (const auto* h = std::get_if<Handle>(&entry.second); h && *h)
                    return *h;
        throw std::runtime_error(("Unknown or incompatible resource " + key).toStdString());
    }
};

QJsonObject textureSettings(const TextureImportSettings& t)
{
    const auto& b = t.basis;
    return {{"colorSpace", int(t.colorSpace)},
            {"mips", t.generateMipmaps},
            {"filter", int(t.mipFilter)},
            {"edges", int(t.mipEdgeMode)},
            {"encoding", int(b.encoding)},
            {"threads", int(b.threadCount)},
            {"swizzle", text(b.inputSwizzle)},
            {"normalMap", b.normalMap},
            {"etcLevel", int(b.etc1sCompressionLevel)},
            {"etcQuality", int(b.etc1sQualityLevel)},
            {"uastcQuality", int(b.uastcQualityLevel)},
            {"rdo", b.uastcRdo},
            {"rdoQuality", b.uastcRdoQualityScalar},
            {"dictionary", int(b.uastcRdoDictionarySize)},
            {"zstd", int(t.zstdLevel)},
            {"transcode", int(t.transcodeFormat)},
            {"highQuality", t.highQualityTranscode}};
}

TextureImportSettings readSettings(const QJsonObject& o)
{
    TextureImportSettings t;
    t.colorSpace = TextureColorSpace(integer(o["colorSpace"], 0, 1));
    t.generateMipmaps = flag(o["mips"]);
    t.mipFilter = TextureMipFilter(integer(o["filter"], 0, 5));
    t.mipEdgeMode = TextureMipEdgeMode(integer(o["edges"], 0, 3));
    auto& b = t.basis;
    b.encoding = KtxPayloadEncoding(integer(o["encoding"], 0, 2));
    b.threadCount = uint32_t(integer(o["threads"], 1, 64));
    b.inputSwizzle = string(o["swizzle"]).toStdString();
    b.normalMap = flag(o["normalMap"]);
    b.etc1sCompressionLevel = uint32_t(integer(o["etcLevel"], 0, 6));
    b.etc1sQualityLevel = uint32_t(integer(o["etcQuality"], 1, 255));
    b.uastcQualityLevel = uint32_t(integer(o["uastcQuality"], 0, 4));
    b.uastcRdo = flag(o["rdo"]);
    b.uastcRdoQualityScalar = float(number(o["rdoQuality"]));
    b.uastcRdoDictionarySize = uint32_t(integer(o["dictionary"], 64, 65536));
    t.zstdLevel = uint32_t(integer(o["zstd"], 0, 22));
    t.transcodeFormat = TextureFormat(integer(o["transcode"], 1, int(TextureFormat::BC7UNorm)));
    t.highQualityTranscode = flag(o["highQuality"]);
    return t;
}

QJsonObject writeMaterial(const Content& c, const References& refs, MaterialAssetHandle h)
{
    const auto& assets = c.assets;
    const auto schema = assets.material(h).materialTemplate();
    const auto info = materialFields(assets, schema, h);
    const auto& state = info.renderState;
    QJsonObject parameters, textures;
    for (const auto& p : info.parameters)
        parameters.insert(text(p.name), encode(p.value));
    for (const auto& t : info.textures)
        textures.insert(text(t.name), refs.id(t.texture));
    QJsonObject result{{"id", refs.id(h)},
                       {"name", text(info.name)},
                       {"parameters", parameters},
                       {"textures", textures},
                       {"transparent", state.transparent()},
                       {"clip", state.alphaClipEnabled},
                       {"threshold", state.alphaClipThreshold},
                       {"doubleSided", state.doubleSided},
                       {"test", state.depth.testEnabled},
                       {"write", state.depth.writeEnabled},
                       {"compare", int(state.depth.compare)}};
    if (schema != c.defaults.materialTemplate)
    {
        const auto layout = describeTemplate(assets.materialTemplate(schema));
        QJsonArray shaders, slots;
        for (auto shader : assets.shaderProgram(layout.program).shaders())
            shaders.append(refs.id(shader));
        for (const auto& slot : layout.textureSlots)
            slots.append(QJsonObject{{"name", text(slot.name)},
                                     {"image", text(slot.imageResource)},
                                     {"sampler", text(slot.samplerResource)},
                                     {"required", slot.required}});
        result["template"] =
            QJsonObject{{"name", text(layout.name)}, {"shaders", shaders}, {"slots", slots}};
    }
    return result;
}

void readMaterial(Content& c, References& refs, const QJsonObject& o)
{
    auto& assets = c.assets;
    auto schema = c.defaults.materialTemplate;
    if (o.contains("template"))
    {
        const auto meta = o["template"].toObject();
        MaterialTemplateAsset::CreateInfo layout;
        layout.name = string(meta["name"]).toStdString();
        ShaderProgramAsset::CreateInfo program;
        program.name = layout.name;
        for (const QJsonValue id : array(meta["shaders"]))
            program.shaders.push_back(refs.get<ShaderAssetHandle>(id));
        layout.program = assets.createShaderProgram(std::move(program));
        for (const QJsonValue s : array(meta["slots"]))
            layout.textureSlots.push_back(
                {string(s["name"]).toStdString(), string(s["image"]).toStdString(),
                 string(s["sampler"]).toStdString(), flag(s["required"])});
        schema = assets.createMaterialTemplate(std::move(layout));
    }
    auto info = materialFields(assets, schema);
    info.name = string(o["name"]).toStdString();
    auto& state = info.renderState;
    state.surfaceType =
        flag(o["transparent"]) ? MaterialSurfaceType::Transparent : MaterialSurfaceType::Opaque;
    state.alphaClipEnabled = flag(o["clip"]);
    state.alphaClipThreshold = float(number(o["threshold"]));
    state.doubleSided = flag(o["doubleSided"]);
    state.depth.testEnabled = flag(o["test"]);
    state.depth.writeEnabled = flag(o["write"]);
    state.depth.compare = DepthCompare(integer(o["compare"], 0, 7));
    const auto params = o["parameters"].toObject();
    const auto bindings = o["textures"].toObject();
    require(params.size() == qsizetype(info.parameters.size()) &&
                bindings.size() == qsizetype(info.textures.size()),
            "Material layout changed since the scene was saved");
    for (auto& p : info.parameters)
        std::visit([&](auto& v) { decode(params[text(p.name)], v); }, p.value);
    for (auto& t : info.textures)
        t.texture = refs.get<TextureAssetHandle>(bindings[text(t.name)], true);
    const auto key = string(o["id"]);
    if (key.startsWith("material"))
        refs.entries.emplace_back(key, assets.createMaterial(std::move(info)));
    else
    {
        const auto existing = refs.get<MaterialAssetHandle>(key);
        require(schema == assets.material(existing).materialTemplate(),
                "Imported material template changed");
        auto replacement = assets.stageMaterialReplacement(existing, std::move(info));
        assets.validateStagedMaterial(replacement);
        assets.commitStagedMaterial(replacement);
    }
}
} // namespace

void writeScene(const Workspace& workspace, const fs::path& file)
{
    const auto& c = workspace.content;
    References refs(c);
    const auto path = displayPath(file);
    const QDir base(displayPath(fs::canonical(fs::absolute(file).parent_path())));
    QJsonArray sources, materials, nodes;
    QJsonObject textures;
    for (const auto& source : c.imports.sources)
    {
        require(!fs::exists(file) || !fs::exists(source.path) || !fs::equivalent(file, source.path),
                "Cannot replace a source asset with a scene");
        sources.append(QJsonObject{{"file", base.relativeFilePath(displayPath(source.path))},
                                   {"stage", int(source.options.stage)},
                                   {"entry", text(source.options.entryPoint)},
                                   {"colorSpace", int(source.options.colorSpace)}});
    }
    for (auto handle : c.assets.textureHandles())
        if (auto* record = c.imports.textures.find(handle); record && record->revision)
            textures[refs.id(handle)] = textureSettings(record->settings);
    int index = 0;
    for (auto handle : c.assets.materialHandles())
    {
        if (handle == c.gridMaterial)
            continue;
        if (refs.find(handle).isEmpty())
            refs.entries.emplace_back(QString("material%1").arg(index++), handle);
        else if (c.assets.contentRevision(handle) == 1)
            continue; // The source owns unedited model materials.
        materials.append(writeMaterial(c, refs, handle));
    }

    for (const auto& n : workspace.scene.nodes())
        nodes.append(
            QJsonObject{{"name", text(n.name)},
                        {"model", refs.id(n.model)},
                        {"parent", n.parent == scene::kInvalidSceneNodeIndex ? -1 : int(n.parent)},
                        {"layers", qint64(n.layerMask.bits())},
                        {"culling", int(n.boundsCullingMode)},
                        {"material", refs.id(n.materialOverride)},
                        {"transform", encode(n.localTransform)}});
    const auto& view = workspace.view;
    const auto angles = view.camera().getRotation();
    const QJsonObject camera{{"pivot", encode(view.pivot())},
                             {"distance", view.distance()},
                             {"yaw", angles.y},
                             {"pitch", angles.x}};
    const QJsonDocument document(QJsonObject{{"format", "RubiaScene"},
                                             {"version", 1},
                                             {"name", text(workspace.scene.name())},
                                             {"sources", sources},
                                             {"cube", bool(c.cube)},
                                             {"materials", materials},
                                             {"textures", textures},
                                             {"nodes", nodes},
                                             {"camera", camera},
                                             {"grid", workspace.showGrid}});
    const auto data = document.toJson();
    QSaveFile output(path);
    require(output.open(QFile::WriteOnly) && output.write(data) == data.size() && output.commit(),
            "Could not write scene " + path);
}

void readScene(SceneDocument& doc, const fs::path& file, const ShaderTarget& target)
{
    QFile input(displayPath(file));
    require(input.open(QFile::ReadOnly), "Cannot open " + input.fileName());
    QJsonParseError error;
    const auto root = QJsonDocument::fromJson(input.readAll(), &error).object();
    require(error.error == QJsonParseError::NoError, error.errorString());
    require(root["format"] == "RubiaScene" && root["version"].toInt() == 1,
            "Unsupported Rubia scene version");
    const QDir base(displayPath(fs::canonical(fs::absolute(file).parent_path())));
    auto& c = doc.content;
    auto& assets = c.assets;
    EditorContext context{assets, doc.scene, nullptr,   c.defaults.defaultMaterial,
                          target, true,      &c.imports};
    for (const QJsonValue s : array(root["sources"]))
    {
        const auto source = base.absoluteFilePath(string(s["file"]));
        ImportOptions options;
        options.stage = ShaderStage(integer(s["stage"], 0, 1));
        options.entryPoint = string(s["entry"]).toStdString();
        options.colorSpace = TextureColorSpace(integer(s["colorSpace"], 0, 1));
        EditorAssetController::restoreSource(context, filePath(source), std::move(options));
    }
    if (flag(root["cube"]))
        c.cube = makeCube(c);
    References refs(c);
    require(root["textures"].isObject(), "Invalid texture settings");
    auto textures = root["textures"].toObject();
    for (auto it = textures.constBegin(); it != textures.constEnd(); ++it)
    {
        const auto h = refs.get<TextureAssetHandle>(it.key());
        auto* record = c.imports.textures.find(h);
        require(record != nullptr, "Texture source missing");
        auto settings = readSettings(it.value().toObject());
        auto cooked =
            TextureReimportQueue::cook(*record, settings, assets.texture(h), record->cookedPath);
        (void)assets.replaceTexture(h, std::move(cooked));
        c.imports.textures.markStarted(h);
        c.imports.textures.markSucceeded(h, std::move(settings));
    }
    std::set<QString> ids;
    for (const QJsonValue material : array(root["materials"]))
    {
        require(ids.insert(string(material["id"])).second, "Duplicate material ID");
        readMaterial(c, refs, material.toObject());
    }
    doc.scene.create({string(root["name"]).toStdString(), {}});
    for (const QJsonValue o : array(root["nodes"]))
    {
        scene::SceneNode n;
        n.name = string(o["name"]).toStdString();
        n.model = refs.get<ModelAssetHandle>(o["model"]);
        n.parent = uint32_t(integer(o["parent"], -1, qint64(doc.scene.nodes().size()) - 1));
        n.layerMask = render::LayerMask::fromBits(uint32_t(integer(o["layers"], 0, UINT32_MAX)));
        n.boundsCullingMode = render::BoundsCullingMode(integer(o["culling"], 0, 1));
        n.materialOverride = refs.get<MaterialAssetHandle>(o["material"], true);
        decode(o["transform"], n.localTransform);
        require(n.localTransform.row(3) == math::Vec4(0, 0, 0, 1), "Invalid scene transform");
        (void)doc.scene.addNode(std::move(n));
    }
    require(render::SceneRenderExtractor{}.extract(doc.scene, assets).size() <= 1024,
            "Scene exceeds viewport capacity");
    doc.grid = flag(root["grid"]);
    const auto view = root["camera"].toObject();
    decode(view["pivot"], doc.pivot);
    decode(view["distance"], doc.distance);
    decode(view["yaw"], doc.yaw);
    decode(view["pitch"], doc.pitch);
    require(doc.distance > 0 && doc.distance <= 1e7f && std::abs(doc.pitch) <= 90,
            "Invalid camera");
}
} // namespace rubia::editor::qt
