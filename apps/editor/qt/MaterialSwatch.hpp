#pragma once
#include "asset/AssetManager.hpp"
#include <QPixmap>
namespace rubia::editor::qt
{
QString materialFieldName(const QString& key);

// A small CPU preview of the built-in PBR factors. It also works without a GPU.
QPixmap materialSwatch(const asset::AssetManager& assets,
                       const asset::MaterialAsset::CreateInfo& material, int size);
} // namespace rubia::editor::qt
