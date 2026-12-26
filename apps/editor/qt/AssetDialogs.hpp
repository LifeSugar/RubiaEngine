#pragma once
#include "asset/AssetFwd.hpp"
class QWidget;

namespace rubia::editor::qt
{
class Workspace;
void editMaterial(QWidget* parent, Workspace&, asset::MaterialAssetHandle source = {},
                  bool duplicate = false);
void createShaderMaterial(QWidget* parent, Workspace&);
void editTexture(QWidget* parent, Workspace&, asset::TextureAssetHandle);
} // namespace rubia::editor::qt
