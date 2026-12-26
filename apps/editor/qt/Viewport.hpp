#pragma once
#include <QWidget>
#include <QTimer>

class QLabel;
class QStackedLayout;
class QToolButton;

namespace rubia::editor::qt
{
class Workspace;
class VulkanViewport;

class Viewport final : public QWidget
{
    Q_OBJECT
public:
    explicit Viewport(Workspace& workspace, bool shaded);
    ~Viewport() override;
    static bool supportsShading();
    QString backend() const;
    void shutdown();

Q_SIGNALS:
    void backendChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void tick();
    void refresh();
    void fallback(const QString& reason);

    Workspace& workspace_;
    QStackedLayout* stack_;
    QWidget* wire_;
    VulkanViewport* gpu_ = nullptr;
    QToolButton* wireButton_;
    QLabel* size_;
    QTimer timer_;
    QPointF last_;
    QPointF press_;
    bool dragged_ = false;
    bool ready_ = false;
};
} // namespace rubia::editor::qt
