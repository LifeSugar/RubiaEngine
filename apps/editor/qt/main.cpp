#include "MainWindow.hpp"
#include "Viewport.hpp"
#include "Workspace.hpp"

#include <QApplication>
#include <QCommandLineParser>

using namespace rubia::editor::qt;

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("Rubia");
    app.setApplicationName("RubiaEditor");
    applyTheme(app);
    QCommandLineParser parser;
    parser.setApplicationDescription("Rubia Engine scene editor");
    parser.addHelpOption();
    parser.addOption({"wireframe", "Use the CPU preview without creating a graphics device."});
    parser.addOption({"default-layout", "Ignore saved layout and leave preferences unchanged."});
    parser.addPositionalArgument("file", "Open one .rubia scene or import assets.", "[file ...]");
    parser.process(app);
    const bool shaded = !parser.isSet("wireframe") && Viewport::supportsShading();
    const auto files = parser.positionalArguments();
    const bool scene = files.size() == 1 && files.first().endsWith(".rubia", Qt::CaseInsensitive);
    Workspace workspace(shaded, Workspace::assetDirectory(),
                        scene ? filePath(files.first()) : fs::path{});
    MainWindow window(workspace, shaded, !parser.isSet("default-layout"));
    if (!scene)
        for (const auto& file : files)
            workspace.import(filePath(file));
    window.show();
    return app.exec();
}
