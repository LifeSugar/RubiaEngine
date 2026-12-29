#include "Viewport.hpp"
#include "Theme.hpp"
#include "Workspace.hpp"
#include "render/SceneRenderExtractor.hpp"
#ifdef RUBIA_QT_VULKAN
#include "VulkanViewport.hpp"
#endif

#include <QApplication>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace rubia::editor::qt
{
namespace
{
// CPU preview for workstations without a presentation device. The mesh and
// camera snapshots are the same ones used by the native viewport.
class WireView final : public QWidget
{
public:
    explicit WireView(Workspace& workspace) : workspace_(workspace)
    {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::StrongFocus);
        setObjectName("wireView");
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        QLinearGradient gradient(0, 0, 0, height());
        gradient.setColorAt(0, "#343b48");
        gradient.setColorAt(1, "#1c2028");
        p.fillRect(rect(), gradient);
        if (width() < 1 || height() < 1)
            return;
        workspace_.view.setAspect(float(width()) / height());
        const auto& camera = workspace_.view.camera();
        const auto vp = camera.getViewProjectionMatrix();
        using namespace math;
        const auto screen = [this](Vec4 v)
        {
            return QPointF((1 + v.x / v.w) * width() * 0.5, (1 - v.y / v.w) * height() * 0.5);
        };
        p.setRenderHint(QPainter::Antialiasing);
        if (workspace_.showGrid)
        {
            const float step =
                std::pow(10.0f, std::floor(std::log10(workspace_.view.distance() * 0.4f)));
            auto line = [&](Vec4 a, Vec4 b, QColor color)
            {
                a = vp * a;
                b = vp * b;
                if (a.z < 0 && b.z < 0)
                    return;
                if (a.z < 0)
                    a = a + (b - a) * (a.z / (a.z - b.z));
                if (b.z < 0)
                    b = b + (a - b) * (b.z / (b.z - a.z));
                p.setPen(color);
                p.drawLine(screen(a), screen(b));
            };
            const float extent = step * 80;
            for (int i = -80; i <= 80; ++i)
            {
                const float x = i * step;
                const QColor stroke = i % 10 == 0 ? "#515966" : "#3b424d";
                line({x, 0, -extent, 1}, {x, 0, extent, 1}, i ? stroke : QColor("#4978b4"));
                line({-extent, 0, x, 1}, {extent, 0, x, 1}, i ? stroke : QColor("#ae5362"));
            }
        }
        const auto& assets = workspace_.content.assets;
        const auto objects = render::SceneRenderExtractor{}.extract(workspace_.scene, assets);
        // Bound repaint cost when inspecting large files without a GPU.
        size_t triangles = 0;
        for (const auto& item : objects)
        {
            const auto& range = assets.mesh(item.mesh).submeshes()[item.submeshIndex];
            triangles += (range.indexed() ? range.indexCount : range.vertexCount) / 3;
        }
        const size_t stride = 3 * std::max<size_t>(1, (triangles + 27999) / 28000);
        struct Face
        {
            QPointF corners[3];
            float depth;
            int light;
        };
        std::vector<Face> faces;
        faces.reserve(std::min<size_t>(triangles, 28000));
        const auto key = normalize(camera.getUpVector() - camera.getRightVector() * 0.55f -
                                   camera.getForwardVector() * 0.8f);
        for (const auto& item : objects)
        {
            if (!item.layerMask.intersects(camera.getCullingMask()))
                continue;
            const auto& mesh = assets.mesh(item.mesh);
            const auto& range = mesh.submeshes()[item.submeshIndex];
            const auto point = [&](size_t i)
            {
                const auto index =
                    range.indexed() ? mesh.indices()[range.firstIndex + i] : range.firstVertex + i;
                return transformPoint(item.objectData.world, mesh.vertices()[index].position);
            };
            const auto count = range.indexed() ? range.indexCount : range.vertexCount;
            for (size_t i = 0; i + 2 < count; i += stride)
            {
                const auto u = point(i), v = point(i + 1), w = point(i + 2);
                const auto a = vp * Vec4(u, 1), b = vp * Vec4(v, 1), c = vp * Vec4(w, 1);
                if (a.z <= 0 || b.z <= 0 || c.z <= 0)
                    continue;
                const auto normal = normalize(cross(v - u, w - u));
                const auto light = int(66 * std::max(0.0f, dot(normal, key)));
                faces.push_back({{screen(a), screen(b), screen(c)}, a.w + b.w + c.w, light});
            }
        }
        // Painter's algorithm keeps dense back edges from washing out the front.
        // With decimated geometry leave faces open instead of filling scattered patches.
        if (stride == 3)
            std::sort(faces.begin(), faces.end(),
                      [](const Face& a, const Face& b) { return a.depth > b.depth; });
        p.setPen(QPen(QColor(190, 207, 235, stride == 3 ? 105 : 62), 0.6));
        for (const auto& face : faces)
        {
            if (stride == 3)
                p.setBrush(QColor(36 + face.light, 45 + face.light, 61 + face.light));
            p.drawConvexPolygon(face.corners, 3);
        }
        const auto box = workspace_.selectionRect(size());
        if (box.isValid())
        {
            p.setPen(QPen(QColor("#f27994"), 1.4));
            for (int x : {-1, 1})
                for (int y : {-1, 1})
                {
                    const QPointF corner(x == 1 ? box.left() : box.right(),
                                         y == 1 ? box.top() : box.bottom());
                    const QPointF mark[] = {corner + QPointF(10 * x, 0), corner,
                                            corner + QPointF(0, 10 * y)};
                    p.drawPolyline(mark, 3);
                }
        }
    }

private:
    Workspace& workspace_;
};
} // namespace

bool Viewport::supportsShading()
{
#ifdef RUBIA_QT_VULKAN
    auto platform = QGuiApplication::platformName();
    return platform != "offscreen" && platform != "minimal";
#else
    return false;
#endif
}

Viewport::Viewport(Workspace& workspace, bool shaded) : workspace_(workspace)
{
    setObjectName("viewport");
    setMinimumSize(290, 180);
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    auto* strip = new QWidget;
    strip->setObjectName("strip");
    strip->setFixedHeight(33);
    auto* tools = row(strip, 8, 3);
    auto* camera = tool(Glyph::Camera, tr("Camera angles"), tr("Perspective"));
    camera->setObjectName("camera");
    auto* angles = new QMenu(camera);
    const auto addAngle = [this, angles](const QString& name, float yaw, float pitch)
    {
        angles->addAction(name, this,
                          [this, yaw, pitch]
                          {
                              workspace_.view.setAngles(yaw, pitch);
                              refresh();
                          });
    };
    addAngle(tr("Three-quarter"), 32, -23);
    angles->addSeparator();
    addAngle(tr("Front"), 0, 0);
    addAngle(tr("Right"), 90, 0);
    addAngle(tr("Back"), 180, 0);
    addAngle(tr("Left"), -90, 0);
    addAngle(tr("Top"), 0, -90);
    addAngle(tr("Bottom"), 0, 90);
    camera->setMenu(angles);
    camera->setPopupMode(QToolButton::InstantPopup);
    tools->addWidget(camera);
    tools->addStretch();
    size_ = label({}, "small");
    tools->addWidget(size_);
    tools->addSpacing(5);
    auto* grid = tool(Glyph::Grid, tr("Toggle ground grid (G)"));
    grid->setObjectName("grid");
    grid->setCheckable(true);
    grid->setChecked(workspace_.showGrid);
    connect(&workspace_, &Workspace::documentReset, grid,
            [this, grid] { grid->setChecked(workspace_.showGrid); });
    grid->setShortcut(Qt::Key_G);
    tools->addWidget(grid);
    wireButton_ = tool(Glyph::Wire, tr("Wireframe (W)"));
    wireButton_->setCheckable(true);
    wireButton_->setChecked(!shaded);
    wireButton_->setEnabled(false);
    wireButton_->setShortcut(Qt::Key_W);
    tools->addWidget(wireButton_);
    auto* frame = tool(Glyph::Frame, tr("Frame scene (F)"));
    frame->setShortcut(Qt::Key_F);
    frame->setObjectName("frame");
    tools->addWidget(frame);
    column->addWidget(strip);
    stack_ = new QStackedLayout;
    column->addLayout(stack_, 1);
    wire_ = new WireView(workspace);
    stack_->addWidget(wire_);
    wire_->installEventFilter(this);
#ifdef RUBIA_QT_VULKAN
    if (shaded)
    {
        try
        {
            gpu_ = new VulkanViewport(workspace_);
            gpu_->installEventFilter(this);
            auto* container = QWidget::createWindowContainer(gpu_);
            container->setFocusPolicy(Qt::StrongFocus);
            stack_->addWidget(container);
            stack_->setCurrentWidget(container);
        }
        catch (const std::exception& error)
        {
            const auto reason = text(error.what());
            QTimer::singleShot(0, this, [this, reason] { fallback(reason); });
        }
    }
#endif
    connect(grid, &QToolButton::toggled, this,
            [this](bool checked)
            {
                workspace_.showGrid = checked;
                refresh();
            });
    connect(frame, &QToolButton::clicked, &workspace_, &Workspace::frame);
    connect(wireButton_, &QToolButton::toggled, this,
            [this](bool wire)
            {
                stack_->setCurrentIndex(wire ? 0 : 1);
                refresh();
                Q_EMIT backendChanged();
            });
    connect(&workspace_, &Workspace::viewChanged, this, &Viewport::refresh);
    connect(&workspace_, &Workspace::selectionChanged, this, &Viewport::refresh);
    connect(&timer_, &QTimer::timeout, this, &Viewport::tick);
    timer_.start(16);
}

Viewport::~Viewport()
{
    shutdown();
}

void Viewport::shutdown()
{
    timer_.stop();
#ifdef RUBIA_QT_VULKAN
    if (gpu_)
        gpu_->shutdown();
#endif
    workspace_.stop(nullptr);
}

void Viewport::refresh()
{
    wire_->update();
#ifdef RUBIA_QT_VULKAN
    if (gpu_)
        gpu_->invalidate();
#endif
}

QString Viewport::backend() const
{
#ifdef RUBIA_QT_VULKAN
    if (gpu_ && !wireButton_->isChecked())
        return ready_ ? "Vulkan  /  " + gpu_->deviceName() : tr("Preparing viewport…");
#endif
    return tr("CPU wireframe");
}

void Viewport::fallback(const QString& reason)
{
#ifdef RUBIA_QT_VULKAN
    if (gpu_)
        gpu_->shutdown();
    gpu_ = nullptr;
#endif
    wireButton_->setChecked(true);
    wireButton_->setEnabled(false);
    stack_->setCurrentWidget(wire_);
    workspace_.report(tr("Using wireframe. %1").arg(reason), true);
    Q_EMIT backendChanged();
}

void Viewport::tick()
{
    const auto pixels = stack_->currentWidget()->size() * devicePixelRatioF();
    size_->setText(QString("%1 × %2").arg(pixels.width()).arg(pixels.height()));
    try
    {
        if (!workspace_.loaded() || !gpu_)
            workspace_.advance(nullptr, !gpu_);
#ifdef RUBIA_QT_VULKAN
        if (gpu_)
        {
            if (!workspace_.loading() && !workspace_.loaded())
                return fallback(tr("Default assets unavailable. See Console for details."));
            if (!workspace_.content.gridError.isEmpty())
                return fallback(workspace_.content.gridError);
            gpu_->tick();
            if (!ready_ && gpu_->ready())
            {
                ready_ = true;
                wireButton_->setEnabled(true);
                Q_EMIT backendChanged();
            }
        }
#endif
    }
    catch (const std::exception& error)
    {
        fallback(text(error.what()));
    }
}

bool Viewport::eventFilter(QObject* watched, QEvent* event)
{
    const auto size = stack_->currentWidget()->size();
    if (size.isEmpty())
        return false;
    switch (event->type())
    {
    case QEvent::MouseButtonPress:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        press_ = last_ = mouse->position();
        dragged_ = false;
        stack_->currentWidget()->setFocus();
        return true;
    }
    case QEvent::MouseMove:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (!mouse->buttons())
            break;
        const auto delta = mouse->position() - last_;
        dragged_ |= (mouse->position() - press_).manhattanLength() >= 3;
        if (!dragged_)
            break;
        last_ = mouse->position();
        if ((mouse->buttons() & (Qt::MiddleButton | Qt::RightButton)) ||
            mouse->modifiers().testFlag(Qt::ShiftModifier))
            workspace_.view.pan(float(-delta.x() / size.height()),
                                float(delta.y() / size.height()));
        else
            workspace_.view.orbit(float(-delta.x() * 0.32), float(-delta.y() * 0.32));
        refresh();
        return true;
    }
    case QEvent::MouseButtonRelease:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (!dragged_ && mouse->button() == Qt::LeftButton)
        {
            const auto p = mouse->position();
            const auto index = workspace_.view.pick(workspace_.scene, workspace_.content.assets,
                                                    float(2 * p.x() / size.width() - 1),
                                                    float(1 - 2 * p.y() / size.height()));
            if (index)
                workspace_.select(SceneNodeTarget{*index});
            else
                workspace_.select({});
        }
        return true;
    }
    case QEvent::Wheel:
    {
        auto* wheel = static_cast<QWheelEvent*>(event);
        const float steps = wheel->pixelDelta().isNull() ? wheel->angleDelta().y() / 120.0f
                                                         : wheel->pixelDelta().y() / 60.0f;
        workspace_.view.zoom(steps);
        refresh();
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}
} // namespace rubia::editor::qt
