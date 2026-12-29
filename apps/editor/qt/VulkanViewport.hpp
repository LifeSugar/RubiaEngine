#pragma once
#include <QImage>
#include <QWindow>
#include <memory>

namespace rubia::editor::qt
{
class Workspace;

// QWindow owns the platform surface. Rubia owns the device, swapchain,
// frame scheduling and uploads. Window mode presents directly without readback.
class VulkanViewport final : public QWindow
{
public:
    enum class Output
    {
        Window,
        Texture
    };
    explicit VulkanViewport(Workspace& workspace, Output output = Output::Window);
    ~VulkanViewport() override;
    void tick();
    void invalidate() { dirty_ = true; }
    void shutdown();
    bool ready() const;
    uint64_t frames() const { return frames_; }
    QString deviceName() const;
    QSize renderSize() const;
    // Blocking readback of the last submitted texture, for tooling only.
    QImage captureTexture() const;

protected:
    bool event(QEvent* event) override;

private:
    struct State;
    std::unique_ptr<State> state_;
    Workspace& workspace_;
    const Output output_;
    bool dirty_ = true;
    bool resize_ = false;
    bool stopped_ = false;
    uint64_t frames_ = 0;
};
} // namespace rubia::editor::qt
