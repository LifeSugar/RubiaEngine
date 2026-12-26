#include "MaterialSwatch.hpp"
#include <QImage>
#include <QHash>
#include <QObject>
#include <algorithm>
#include <cmath>

namespace rubia::editor::qt
{
namespace
{
template <class T>
T parameter(const asset::MaterialAsset::CreateInfo& info, const char* name, T fallback)
{
    for (const auto& item : info.parameters)
        if (item.name == name)
            if (const auto* value = std::get_if<T>(&item.value))
                return *value;
    return fallback;
}

QImage albedoMap(const asset::AssetManager& assets,
                 const asset::MaterialAsset::CreateInfo& material)
{
    for (const auto& binding : material.textures)
    {
        if (binding.name != "baseColorTexture" || !assets.contains(binding.texture))
            continue;
        const auto& texture = assets.texture(binding.texture);
        if (texture.format() == asset::TextureFormat::RGBA8UNorm)
            return {reinterpret_cast<const uchar*>(texture.payload().data()), int(texture.width()),
                    int(texture.height()), QImage::Format_RGBA8888};
    }
    return {};
}
} // namespace

QString materialFieldName(const QString& key)
{
    static const QHash<QString, QString> titles{
        {"baseColorFactor", QObject::tr("Base color")},
        {"roughnessFactor", QObject::tr("Roughness")},
        {"metallicFactor", QObject::tr("Metallic")},
        {"emissiveFactor", QObject::tr("Emission")},
        {"baseColorTexture", QObject::tr("Base color")},
        {"metallicRoughnessTexture", QObject::tr("Metallic / rough.")},
        {"normalTexture", QObject::tr("Normal")},
        {"occlusionTexture", QObject::tr("Occlusion")},
        {"emissiveTexture", QObject::tr("Emission")}};
    return titles.value(key, key);
}

QPixmap materialSwatch(const asset::AssetManager& assets,
                       const asset::MaterialAsset::CreateInfo& material, int size)
{
    const auto color = parameter(material, "baseColorFactor", math::Vec4(1.0f));
    const auto emission = parameter(material, "emissiveFactor", math::Vec3(0.0f));
    const float metal = std::clamp(parameter(material, "metallicFactor", 0.0f), 0.0f, 1.0f);
    const float roughness = std::clamp(parameter(material, "roughnessFactor", 0.5f), 0.0f, 1.0f);
    const auto map = albedoMap(assets, material);
    QImage result(size, size, QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float u = (x + 0.5f) / size, v = (y + 0.5f) / size;
            const float nx = 2 * u - 1, ny = 1 - 2 * v;
            const float r2 = nx * nx + ny * ny;
            if (r2 >= 1)
                continue;
            const auto pixel = map.isNull()
                                   ? qRgb(255, 255, 255)
                                   : map.pixel(int(u * map.width()), int(v * map.height()));
            const float nz = std::sqrt(1 - r2);
            const float key = std::max(0.0f, -0.49f * nx + 0.71f * ny + 0.5f * nz);
            const float half = std::max(0.0f, -0.283f * nx + 0.41f * ny + 0.866f * nz);
            const float rim = std::pow(1 - nz, 3.0f);
            const float specular =
                std::pow(half, 5.0f + 170.0f * (1 - roughness) * (1 - roughness));
            auto channel = [&](int i, int sample)
            {
                const float base = color[i] * std::pow(sample / 255.0f, 2.2f);
                const float diffuse = base * (0.09f + key * 0.85f) * (1 - 0.75f * metal);
                const float gloss = (0.16f + base * metal) * (1.0f - 0.8f * roughness) * specular;
                const float lit = diffuse + gloss + rim * 0.34f + emission[i];
                return qRound(255 * std::pow(std::clamp(lit, 0.0f, 1.0f), 1.0f / 2.2f));
            };
            result.setPixel(x, y,
                            qRgba(channel(0, qRed(pixel)), channel(1, qGreen(pixel)),
                                  channel(2, qBlue(pixel)),
                                  qRound(255 * std::min(1.0f, (1 - r2) * size * 0.25f))));
        }
    return QPixmap::fromImage(result);
}
} // namespace rubia::editor::qt
