#pragma once

#include <QWidget>
#include "Workspace.hpp"
class QLineEdit;
class QListWidget;
class QLabel;
class QToolButton;
class QComboBox;

namespace rubia::editor::qt
{
class Browser final : public QWidget
{
    Q_OBJECT
public:
    explicit Browser(Workspace& workspace);
    void chooseDirectory();
    void importFiles();
    void openFile(fs::path file, bool requestOptions = true);

Q_SIGNALS:
    void sceneRequested(const QString& file);

private:
    void refresh();
    void browse(const fs::path& path);
    void activate(int index);
    Workspace& workspace_;
    QListWidget* rail_;
    QListWidget* items_;
    QLineEdit* search_;
    QLineEdit* path_;
    QToolButton* list_;
    QToolButton* up_;
    QToolButton* refresh_;
    std::vector<InspectorTarget> targets_;
    std::vector<fs::path> paths_;
};
} // namespace rubia::editor::qt
