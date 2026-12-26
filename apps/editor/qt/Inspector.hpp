#pragma once
#include "Workspace.hpp"
#include "Theme.hpp"
#include <QScrollArea>

class QVBoxLayout;

namespace rubia::editor::qt
{
class Inspector final : public QScrollArea
{
public:
    explicit Inspector(Workspace& workspace);

private:
    void rebuild();
    void heading(Glyph glyph, const QString& name, const QString& type);
    void section(const QString& name);
    void field(const QString& key, const QString& value);
    void link(const QString& caption, InspectorTarget target);
    void transform(uint32_t index);
    void model(asset::ModelAssetHandle handle);
    void material(asset::MaterialAssetHandle handle);
    void texture(asset::TextureAssetHandle handle);
    void node(uint32_t index);
    Workspace& workspace_;
    QVBoxLayout* form_ = nullptr;
};
} // namespace rubia::editor::qt
