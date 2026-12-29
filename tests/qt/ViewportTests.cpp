#include "VulkanViewport.hpp"
#include "Workspace.hpp"
#include "content/MaterialTools.hpp"
#include <QTemporaryDir>
#include <QApplication>
#include <QTimer>
#include <QWidget>
#include <iostream>

using namespace rubia::editor::qt;

namespace
{
void checkPixels(const VulkanViewport& viewport, const QRectF& box)
{
    const auto image = viewport.captureTexture();
    if (image.isNull() || image.size() != viewport.renderSize())
        throw std::runtime_error("readback does not match the resized viewport");
    if (const auto path = qEnvironmentVariable("RUBIA_TEST_CAPTURE");
        !path.isEmpty() && !image.save(path + "-shaded.png"))
        throw std::runtime_error("could not save Vulkan readback");
    const auto ratio = viewport.devicePixelRatio();
    int bright = 0;
    for (int y = 0; y < image.height(); y += 4)
        for (int x = 0; x < image.width(); x += 4)
            if (image.pixelColor(x, y).green() > 140)
                ++bright;
    if (bright < image.width() * image.height() / 1600)
        throw std::runtime_error("model missing from the rendered image");
    for (auto corner : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()})
    {
        int colored = 0;
        const auto center = (corner * ratio).toPoint();
        const auto radius = qRound(8 * ratio);
        for (int y = center.y() - radius; y <= center.y() + radius; ++y)
            for (int x = center.x() - radius; x <= center.x() + radius; ++x)
                if (image.valid(x, y))
                {
                    auto color = image.pixelColor(x, y);
                    if (color.red() > 140 && color.red() > color.green() + 45 &&
                        color.blue() > color.green())
                        ++colored;
                }
        if (colored < 4)
            throw std::runtime_error("selection marker missing at projected corner");
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    Workspace workspace(true);
    const bool capture = app.arguments().contains("--capture");
    auto* surface = new VulkanViewport(workspace, capture ? VulkanViewport::Output::Texture
                                                          : VulkanViewport::Output::Window);
    std::unique_ptr<QWidget> host(QWidget::createWindowContainer(surface));
    host->setWindowTitle("Rubia viewport test");
    host->resize(720, 480);
    host->show();
    QObject::connect(&workspace, &Workspace::viewChanged, surface, &VulkanViewport::invalidate);
    QObject::connect(&workspace, &Workspace::logged,
                     [](const QString& message, bool error)
                     {
                         std::clog << message.toStdString() << std::endl;
                         if (error)
                             QCoreApplication::exit(1);
                     });
    workspace.import(Workspace::assetDirectory() / "Models/Suzanne.glb");
    QTimer step;
    bool resized = false;
    QTemporaryDir temp;
    const auto path = temp.filePath("albedo.png");
    const auto file = filePath(temp.filePath("test.rubia"));
    int phase = 0;
    rubia::asset::TextureAssetHandle texture;
    rubia::asset::MaterialAssetHandle material;
    rubia::asset::AssetDomainId savedDomain;
    QImage original;
    const auto writeImage = [&](QColor color)
    {
        QImage data(32, 32, QImage::Format_RGBA8888);
        data.fill(color);
        if (!data.save(path))
            throw std::runtime_error("PNG write failed");
    };
    uint64_t beforeResize = 0;
    QObject::connect(
        &step, &QTimer::timeout,
        [&]
        {
            try
            {
                if (!workspace.loaded())
                    workspace.advance(nullptr, false);
                surface->tick();
                if (workspace.busy() || !surface->ready() || !surface->frames())
                    return;
                if (phase < 7 && workspace.scene.nodes().size() != 1)
                    throw std::runtime_error("Model was not published");
                if (!resized)
                {
                    beforeResize = surface->frames();
                    host->resize(800, 512);
                    resized = true;
                }
                else if (surface->frames() > beforeResize)
                {
                    if (surface->renderSize() != surface->size() * surface->devicePixelRatio())
                        throw std::runtime_error("swapchain does not match the native framebuffer");
                    using namespace rubia;
                    auto& content = workspace.content;
                    auto& assets = content.assets;
                    if (phase == 1)
                    {
                        texture = std::get<asset::TextureAssetHandle>(workspace.selection.target());
                        auto info =
                            editor::materialFields(assets, content.defaults.materialTemplate,
                                                   content.defaults.defaultMaterial);
                        info.name = "GPU preview";
                        for (auto& binding : info.textures)
                            if (binding.name == "baseColorTexture")
                                binding.texture = texture;
                        workspace.controller.createMaterial(std::move(info));
                        ++phase;
                        return;
                    }
                    if (phase == 2)
                    {
                        material =
                            std::get<asset::MaterialAssetHandle>(workspace.selection.target());
                        workspace.controller.assignMaterial(0, material);
                        ++phase;
                        return;
                    }
                    if (phase == 3)
                    {
                        if (capture)
                            original = surface->captureTexture();
                        auto info = editor::materialFields(
                            assets, content.defaults.materialTemplate, material);
                        info.name = "Updated GPU preview";
                        info.renderState.doubleSided = true;
                        for (auto& param : info.parameters)
                            if (param.name == "baseColorFactor")
                                param.value = math::Vec4(0.2f, 1.0f, 1.0f, 1.0f);
                        workspace.controller.updateMaterial(material, std::move(info));
                        ++phase;
                        return;
                    }
                    if (phase == 4)
                    {
                        if (assets.contentRevision(material) == 1 ||
                            (capture && original == surface->captureTexture()))
                            throw std::runtime_error("Shared material edit did not reach the GPU");
                        if (capture)
                            original = surface->captureTexture();
                        writeImage(Qt::blue);
                        auto settings = content.imports.textures.find(texture)->settings;
                        settings.generateMipmaps = true;
                        if (!workspace.reimport(texture, settings))
                            throw std::runtime_error("Reimport rejected");
                        ++phase;
                        return;
                    }
                    if (phase == 5)
                    {
                        if (assets.texture(texture).mipLevels().size() != 6 ||
                            (capture && original == surface->captureTexture()))
                            throw std::runtime_error("Reimport did not refresh existing material");
                        if (capture)
                            original = surface->captureTexture();
                        savedDomain = assets.domain();
                        if (!workspace.saveScene(file) || !workspace.openScene(file))
                            throw std::runtime_error("Scene roundtrip failed");
                        beforeResize = surface->frames();
                        ++phase;
                        return;
                    }
                    if (phase == 6)
                    {
                        if (savedDomain == assets.domain() ||
                            assets.material(workspace.scene.nodes().at(0).materialOverride)
                                    .name() != "Updated GPU preview" ||
                            (capture && original != surface->captureTexture()))
                            throw std::runtime_error(
                                "Reopened scene did not reproduce its original image");
                        if (!workspace.openScene(Workspace::assetDirectory() /
                                                 "Scenes/MaterialStudy.rubia"))
                            throw std::runtime_error("Could not open example");
                        beforeResize = surface->frames();
                        ++phase;
                        return;
                    }
                    if (phase == 7)
                    {
                        if (workspace.scene.nodes().size() != 6)
                            throw std::runtime_error("Material study missing instances");
                        if (const auto prefix = qEnvironmentVariable("RUBIA_TEST_CAPTURE");
                            capture && !prefix.isEmpty())
                            if (!surface->captureTexture().save(prefix + "-study.png"))
                                throw std::runtime_error("Example capture failed");
                        step.stop();
                        std::cout << "Material, texture and scene roundtrip on "
                                  << surface->deviceName().toStdString() << std::endl;
                        app.exit(0);
                        return;
                    }
                    const auto rect = workspace.selectionRect(surface->size());
                    if (!rect.contains(QPointF(surface->width() / 2.0, surface->height() / 2.0)))
                        throw std::runtime_error("selection not aligned with logical viewport");
                    if (capture)
                        checkPixels(*surface, rect);
                    writeImage(Qt::red);
                    workspace.import(filePath(path));
                    ++phase;
                }
            }
            catch (const std::exception& e)
            {
                std::cerr << e.what() << std::endl;
                app.exit(1);
            }
        });
    QTimer::singleShot(45000, [] { QCoreApplication::exit(2); });
    step.start(16);
    return app.exec();
}
