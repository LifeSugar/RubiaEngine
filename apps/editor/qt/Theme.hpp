#pragma once

#include <QIcon>
#include <QColor>

class QApplication;
class QToolButton;
class QLineEdit;
class QLabel;
class QHBoxLayout;
class QWidget;

namespace rubia::editor::qt
{
enum class Glyph
{
    Scene,
    Cube,
    Mesh,
    Material,
    Texture,
    Folder,
    Open,
    Code,
    Console,
    Inspect,
    Search,
    Close,
    Float,
    Back,
    Up,
    Reload,
    Plus,
    Minus,
    Undo,
    Redo,
    Grid,
    Frame,
    Wire,
    Camera,
    Eye,
    Hidden,
    Layout,
    Reset,
    Import,
    Down,
    Right,
    List
};

void applyTheme(QApplication& app);
QIcon icon(Glyph glyph, QColor color = QColor("#b9c1cc"));
QToolButton* tool(Glyph glyph, const QString& tip, const QString& caption = {});
QLineEdit* searchBox(const QString& hint);
QLabel* label(const QString& name, const char* role = "secondary");
QHBoxLayout* row(QWidget* parent, int margin = 6, int spacing = 4);
} // namespace rubia::editor::qt
