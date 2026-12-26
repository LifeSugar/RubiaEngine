#include "App.hpp"
#include "gallery/PreparationGallery.hpp"

#ifdef RUBIA_QT_EDITOR_PATH
#include <cerrno>
#include <filesystem>
#include <system_error>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#endif

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string_view>

namespace
{
#ifdef RUBIA_QT_EDITOR_PATH
// The runtime launches the standalone Qt editor without linking Qt.
int launchEditor(const char* executable)
{
    namespace fs = std::filesystem;
    const auto built = fs::u8path(RUBIA_QT_EDITOR_PATH);
    auto path = fs::absolute(executable).parent_path();
#ifdef __APPLE__
    path /= "RubiaEditor.app/Contents/MacOS";
#endif
    path /= built.filename();
    if (!fs::path(executable).has_parent_path() || !fs::is_regular_file(path))
        path = built;
#ifdef _WIN32
    const auto result =
        _wspawnl(_P_WAIT, path.c_str(), L"RubiaEditor", static_cast<const wchar_t*>(nullptr));
    if (result >= 0)
        return int(result);
#else
    execl(path.c_str(), path.c_str(), static_cast<char*>(nullptr));
#endif
    throw std::system_error(errno, std::generic_category(), "Could not start RubiaEditor");
}
#endif

void printHelp()
{
#ifdef RUBIA_QT_EDITOR_PATH
    std::cout << "VulkanApp [--editor [--empty]]   Qt 6 editor (default)\n";
#else
    std::cout << "VulkanApp                       Runtime (default)\n";
#endif
    std::cout << "VulkanApp --runtime             Empty runtime\n"
                 "VulkanApp --preparation-gallery Material gallery\n";
    if (rubia::runtime::App::supportsDebugOverlay())
        std::cout << "Append --debug-overlay to either runtime mode. F3 toggles diagnostics.\n";
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
#ifdef RUBIA_QT_EDITOR_PATH
        const std::string_view option = argc == 1 ? "--editor" : argv[1];
#else
        const std::string_view option = argc == 1 ? "--runtime" : argv[1];
#endif
        if (argc == 2 && (option == "--help" || option == "-h"))
        {
            printHelp();
            return EXIT_SUCCESS;
        }
        if (option == "--editor" &&
            (argc <= 2 || (argc == 3 && std::string_view(argv[2]) == "--empty")))
        {
#ifdef RUBIA_QT_EDITOR_PATH
            return launchEditor(argv[0]);
#else
            std::cerr << "Qt 6 editor unavailable. Build with RUBIA_BUILD_QT_EDITOR=ON.\n";
            return EXIT_FAILURE;
#endif
        }
        const bool debug = argc == 3 && std::string_view(argv[2]) == "--debug-overlay";
        const bool gallery = option == "--preparation-gallery";
        if ((!gallery && option != "--runtime" && option != "--empty") || (argc > 2 && !debug))
        {
            std::cerr << "Invalid arguments. Use --help for launch options.\n";
            return EXIT_FAILURE;
        }
        if (debug && !rubia::runtime::App::supportsDebugOverlay())
        {
            std::cerr << "Runtime overlay unavailable. Build with RUBIA_ENABLE_IMGUI_DEBUG=ON.\n";
            return EXIT_FAILURE;
        }
        if (gallery)
            rubia::runtime::PreparationGallery::run(debug);
        else
        {
            rubia::runtime::App::RunConfig config;
            config.debugOverlay = debug;
            rubia::runtime::App app;
            app.run(config);
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "[FATAL] " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
