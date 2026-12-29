#include "Theme.hpp"

#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QProxyStyle>
#include <QStyleOption>
#include <QToolButton>

namespace rubia::editor::qt
{
namespace
{
void draw(QPainter& p, Glyph glyph, QColor color)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    auto line = [&](int x, int y, int u, int v)
    {
        p.drawLine(x, y, u, v);
    };
    auto path = [&](std::initializer_list<QPointF> points)
    {
        p.drawPolyline(points.begin(), int(points.size()));
    };
    auto box = [&](int x, int y, int w, int h)
    {
        p.drawRoundedRect(QRectF(x, y, w, h), 1.5, 1.5);
    };
    auto circle = [&](int x, int y, int radius)
    {
        p.drawEllipse(QPoint(x, y), radius, radius);
    };
    switch (glyph)
    {
    case Glyph::Scene:
        box(7, 2, 6, 5);
        box(2, 13, 6, 5);
        box(12, 13, 6, 5);
        path({{5, 13}, {5, 10}, {15, 10}, {15, 13}});
        line(10, 7, 10, 10);
        break;
    case Glyph::Wire:
    case Glyph::Cube:
        path(
            {{10, 1.5}, {17.5, 5.5}, {17.5, 14.5}, {10, 18.5}, {2.5, 14.5}, {2.5, 5.5}, {10, 1.5}});
        path({{2.5, 5.5}, {10, 10}, {17.5, 5.5}});
        line(10, 10, 10, 18);
        if (glyph == Glyph::Wire)
        {
            path({{2.5, 14.5}, {10, 10}, {17.5, 14.5}});
            line(10, 2, 10, 10);
        }
        break;
    case Glyph::Mesh:
        path({{3, 4}, {17, 4}, {10, 17}, {3, 4}});
        p.setBrush(color);
        circle(3, 4, 1);
        circle(17, 4, 1);
        circle(10, 17, 1);
        break;
    case Glyph::Material:
        circle(10, 10, 8);
        p.setBrush(color);
        p.drawChord(QRectF(2, 2, 16, 16), 45 * 16, -180 * 16);
        break;
    case Glyph::Texture:
        box(2, 3, 16, 14);
        circle(7, 7, 1);
        path({{3, 15}, {7, 11}, {10, 14}, {14, 9}, {18, 13}});
        break;
    case Glyph::Folder:
    case Glyph::Open:
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 52));
        path({{2, 16}, {2, 4}, {8, 4}, {10, 6}, {18, 6}, {18, 16}, {2, 16}});
        p.drawRect(QRectF(2, 8, 16, 8));
        break;
    case Glyph::Code:
        path({{6, 5}, {1, 10}, {6, 15}});
        path({{14, 5}, {19, 10}, {14, 15}});
        line(12, 3, 8, 17);
        break;
    case Glyph::Console:
        path({{3, 4}, {9, 10}, {3, 16}});
        line(10, 16, 17, 16);
        break;
    case Glyph::Inspect:
        line(3, 5, 17, 5);
        line(3, 10, 17, 10);
        line(3, 15, 17, 15);
        p.setBrush(color);
        circle(7, 5, 1);
        circle(13, 10, 1);
        circle(6, 15, 1);
        break;
    case Glyph::Search:
        circle(8, 8, 6);
        line(13, 13, 18, 18);
        break;
    case Glyph::Close:
        line(5, 5, 15, 15);
        line(5, 15, 15, 5);
        break;
    case Glyph::Float:
        box(3, 6, 11, 11);
        path({{6, 4}, {6, 3}, {17, 3}, {17, 14}, {16, 14}});
        break;
    case Glyph::Back:
        path({{9, 3}, {2, 10}, {9, 17}});
        line(2, 10, 18, 10);
        break;
    case Glyph::Up:
        path({{3, 9}, {10, 2}, {17, 9}});
        line(10, 2, 10, 18);
        break;
    case Glyph::Reload:
    case Glyph::Reset:
        p.drawArc(QRectF(3, 3, 14, 14), 50 * 16, 284 * 16);
        path({{11, 7}, {17, 7}, {17, 1}});
        break;
    case Glyph::Plus:
        line(10, 3, 10, 17);
        [[fallthrough]];
    case Glyph::Minus:
        line(3, 10, 17, 10);
        break;
    case Glyph::Redo:
        p.translate(20, 0);
        p.scale(-1, 1);
        [[fallthrough]];
    case Glyph::Undo:
        path({{7, 3}, {2, 8}, {7, 13}});
        line(2, 8, 12, 8);
        p.drawArc(QRectF(6, 8, 12, 12), 90 * 16, -105 * 16);
        break;
    case Glyph::Grid:
        path({{10, 3}, {19, 10}, {10, 17}, {1, 10}, {10, 3}});
        path({{4, 8}, {13, 15}});
        path({{7, 5}, {16, 12}});
        path({{7, 15}, {16, 8}});
        path({{4, 12}, {13, 5}});
        break;
    case Glyph::Frame:
        for (int i = 0; i < 4; i++)
        {
            path({{3, 8}, {3, 3}, {8, 3}});
            p.translate(20, 0);
            p.rotate(90);
        }
        circle(10, 10, 2);
        break;
    case Glyph::Camera:
        box(2, 5, 11, 10);
        path({{13, 8}, {18, 5}, {18, 15}, {13, 12}});
        break;
    case Glyph::Hidden:
        line(3, 3, 17, 17);
        [[fallthrough]];
    case Glyph::Eye:
    {
        QPainterPath eye;
        eye.moveTo(1, 10);
        eye.cubicTo(6, 2, 14, 2, 19, 10);
        eye.cubicTo(14, 18, 6, 18, 1, 10);
        p.drawPath(eye);
        circle(10, 10, 2);
        break;
    }
    case Glyph::Layout:
        box(2, 3, 16, 14);
        line(7, 3, 7, 17);
        line(13, 3, 13, 17);
        line(7, 12, 13, 12);
        break;
    case Glyph::Import:
        path({{3, 13}, {3, 17}, {17, 17}, {17, 13}});
        line(10, 2, 10, 13);
        path({{5, 8}, {10, 13}, {15, 8}});
        break;
    case Glyph::Right:
        path({{8, 5}, {13, 10}, {8, 15}});
        break;
    case Glyph::Down:
        path({{5, 8}, {10, 13}, {15, 8}});
        break;
    case Glyph::List:
        for (int y : {5, 10, 15})
        {
            line(3, y, 4, y);
            line(8, y, 17, y);
        }
        break;
    }
}

class EditorStyle final : public QProxyStyle
{
public:
    EditorStyle() : QProxyStyle("Fusion") {}
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override
    {
        if (element != PE_IndicatorBranch)
            return QProxyStyle::drawPrimitive(element, option, painter, widget);
        if (option->state & State_Children)
        {
            auto r = option->rect;
            const auto shape = option->state & State_Open ? Glyph::Down : Glyph::Right;
            icon(shape).paint(painter, QRect(r.center() - QPoint(7, 7), QSize(14, 14)));
        }
    }
};
} // namespace

QIcon icon(Glyph glyph, QColor color)
{
    QPixmap bitmap(60, 60);
    bitmap.fill(Qt::transparent);
    QPainter p(&bitmap);
    p.scale(3, 3);
    draw(p, glyph, color);
    p.end();
    return QIcon(bitmap);
}

QToolButton* tool(Glyph glyph, const QString& tip, const QString& caption)
{
    auto* button = new QToolButton;
    button->setIcon(icon(glyph));
    button->setIconSize({16, 16});
    button->setToolTip(tip);
    button->setAccessibleName(caption.isEmpty() ? tip : caption);
    button->setAutoRaise(true);
    if (!caption.isEmpty())
    {
        button->setText(caption);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    return button;
}

QLineEdit* searchBox(const QString& hint)
{
    auto* field = new QLineEdit;
    field->setPlaceholderText(hint);
    field->setAccessibleName(hint);
    field->setClearButtonEnabled(true);
    field->addAction(icon(Glyph::Search, "#87909d"), QLineEdit::LeadingPosition);
    return field;
}

QLabel* label(const QString& name, const char* role)
{
    auto* result = new QLabel(name);
    result->setTextFormat(Qt::PlainText);
    result->setProperty("role", role);
    return result;
}

QHBoxLayout* row(QWidget* parent, int margin, int spacing)
{
    auto* r = new QHBoxLayout(parent);
    r->setContentsMargins(margin, 0, margin, 0);
    r->setSpacing(spacing);
    return r;
}

void applyTheme(QApplication& app)
{
    app.setStyle(new EditorStyle);
    auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPixelSize(12);
    app.setFont(font);
    QPalette colors;
    colors.setColor(QPalette::Window, "#202329");
    colors.setColor(QPalette::WindowText, "#e0e4eb");
    colors.setColor(QPalette::Base, "#1b1e24");
    colors.setColor(QPalette::AlternateBase, "#22252b");
    colors.setColor(QPalette::Text, "#e0e4eb");
    colors.setColor(QPalette::Button, "#30343c");
    colors.setColor(QPalette::ButtonText, "#e0e4eb");
    colors.setColor(QPalette::Highlight, "#5b3240");
    colors.setColor(QPalette::HighlightedText, "#fff5f6");
    colors.setColor(QPalette::PlaceholderText, "#88909d");
    colors.setColor(QPalette::ToolTipBase, "#343840");
    colors.setColor(QPalette::ToolTipText, "#f1f3f6");
    for (auto role : {QPalette::Text, QPalette::ButtonText, QPalette::WindowText})
        colors.setColor(QPalette::Disabled, role, "#747c89");
    app.setPalette(colors);
    app.setStyleSheet(R"(
QMainWindow { background:#111318; }
QMainWindow::separator, QSplitter::handle { background:#121419; width:4px; height:4px; }
QMainWindow::separator:hover, QSplitter::handle:hover { background:#c6556c; }
QDockWidget { border:0; }
QWidget#panel, QWidget#inspector { background:#202329; }
QStatusBar::item { border:none; }
QWidget#strip { background:#272a31; border-bottom:1px solid #14161b; }
QWidget#toolbar { background:#22252b; border-bottom:1px solid #121419; }
QWidget#bar { background:#1b1e23; border-top:1px solid #121419; }
QLabel[role=title] { color:#eef1f6; font-weight:600; }
QLabel[role=secondary] { color:#a1aab8; }
QLabel[role=small] { color:#99a3b2; font-size:11px; }
QLabel[role=caption] { color:#c0c7d1; font-size:10px; font-weight:600; letter-spacing:1px; }
QLabel[role=brand] { color:#f1f3f7; font-size:14px; font-weight:700; letter-spacing:1px; }
QLabel[role=count] { color:#aab3c0; font-size:11px; padding:0 5px; border-radius:3px; background:#343842; }
QLabel[role=accent] { color:#ff8999; font-weight:600; }
QFrame#rule { background:#393d46; border:none; }
QToolButton, QPushButton { border:1px solid transparent; border-radius:4px; padding:3px 4px; min-height:16px; }
QPushButton { background:#30343c; border-color:#40454e; padding:3px 8px; }
QPushButton#applyAsset { background:#ac3854; border-color:#c8516c; color:#ffffff; font-weight:600; padding:4px 13px; }
QPushButton#applyAsset:hover { background:#c64562; }
QSlider::groove:horizontal { height:4px; border-radius:2px; background:#3c434f; }
QSlider::sub-page:horizontal { background:#b54a63; border-radius:2px; }
QSlider::handle:horizontal { background:#f08ba1; border-radius:5px; width:10px; margin:-3px 0; }
QCheckBox { spacing:6px; min-height:21px; }
QToolButton:hover, QPushButton:hover { background:#393e48; color:#ffffff; }
QToolButton:checked { background:#52303d; color:#ffabb7; border-color:#784052; }
QToolButton:pressed, QPushButton:pressed { background:#191c22; }
QToolButton#primary { color:#ffeef0; background:#a33550; padding:4px 8px; font-weight:600; }
QToolButton#primary:hover { background:#c1435f; }
QToolButton#camera { color:#eef1f6; font-weight:600; }
QToolButton#link { color:#ed94a6; text-align:left; }
QToolButton#tab { padding:4px 8px; border-radius:0; border-bottom:2px solid transparent; }
QToolButton#tab:checked { background:#2b2e36; color:#f7f9fb; border:0; border-bottom:2px solid #e3637c; }
QToolButton::menu-indicator { image:none; width:0; }
QToolButton:focus, QPushButton:focus { border-color:#bb5167; }
QLineEdit,QDoubleSpinBox,QComboBox { background:#181b20; color:#e1e5ec; border:1px solid #343841; border-radius:4px; padding:2px 5px; min-height:18px; }
QLineEdit:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color:#d45c75; }
QDoubleSpinBox { padding:1px 3px; }

QAbstractItemView { border:0; outline:0; background:#202329; selection-color:#fff3f6; selection-background-color:#54303d; }
QTreeView::item,QListWidget::item { min-height:22px; padding:0 3px; }
QTreeView::item:hover,QListWidget::item:hover { background:#303640; }
QTreeView::item:selected,QListWidget::item:selected { color:#fff2f6; background:#553040; }
QListWidget#rail { background:#1c1f25; padding:4px; border-right:1px solid #14161a; }
QListWidget#rail::item { min-height:25px; padding:0 5px; }
QScrollArea, QPlainTextEdit { border:0; background:transparent; }
QScrollBar:vertical { background:transparent; width:9px; margin:0; }
QScrollBar:horizontal { background:transparent; height:9px; margin:0; }
QScrollBar::handle { background:#474d58; min-height:24px; min-width:24px; border:2px solid #202329; border-radius:4px; }
QScrollBar::handle:hover { background:#656d79; }
QScrollBar::add-line, QScrollBar::sub-line { height:0; width:0; }
QScrollBar::add-page,QScrollBar::sub-page { background:none; }
QMenuBar { background:transparent; }
QMenuBar::item { background:transparent; padding:4px 7px; border-radius:3px; }
QMenuBar::item:selected { background:#3b404b; }
QMenu { background:#272b33; color:#e1e5ea; padding:4px; border:1px solid #404550; }
QMenu::item { padding:5px 22px; border-radius:3px; }
QMenu::item:selected { background:#603544; }
QMenu::separator { height:1px; background:#3d414c; margin:4px; }
QToolTip { background:#353a44; color:#f3f5f8; border:1px solid #4a515f; padding:3px 5px; }
)");
}
} // namespace rubia::editor::qt
