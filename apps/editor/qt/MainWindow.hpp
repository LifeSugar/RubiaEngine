#pragma once

#include "Theme.hpp"
#include <QMainWindow>

class QTreeWidget;
class QPlainTextEdit;
class QStackedWidget;
class QTreeWidgetItem;
class QHBoxLayout;

namespace rubia::editor::qt
{
class Browser;
class Workspace;
class Viewport;

class MainWindow final : public QMainWindow
{
public:
    MainWindow(Workspace& workspace, bool shaded, bool rememberLayout);
    void resetLayout();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QDockWidget* dock(const char* id, const QString& title, Glyph glyph, QWidget* panel);
    bool save(bool saveAs);
    bool confirmDiscard();
    void updateDocument();
    void makeHierarchy();
    void makeBrowser();
    void makeToolbar();
    void makeStatusBar();
    void updateHierarchy();
    void syncSelection();
    void syncNode(uint32_t index);
    void filterTree(const QString& query);
    void showConsole(bool console);

    Workspace& workspace_;
    const bool rememberLayout_;
    Viewport* viewport_;
    QDockWidget* left_;
    QDockWidget* right_;
    QDockWidget* bottom_;
    QTreeWidget* tree_;
    QLineEdit* filter_;
    QLabel* count_;
    QLabel* hint_;
    QList<QTreeWidgetItem*> nodes_;
    QStackedWidget* pages_ = nullptr;
    QToolButton* filesTab_;
    QToolButton* logTab_;
    Browser* browser_;
    QPlainTextEdit* log_;
    QLabel* status_;
};
} // namespace rubia::editor::qt
