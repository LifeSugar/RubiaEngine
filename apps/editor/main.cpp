#include "App.hpp"
#include "EditorApp.hpp"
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

#include <array>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>

namespace
{
#ifdef RUBIA_QT_EDITOR_PATH
// Keep the legacy process free of Qt and the editor free of GLFW/ImGui.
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

struct LaunchOption
{
    std::string_view argument;
    std::string_view label;
};

constexpr std::array<LaunchOption, 3> launchOptions{{
#ifdef RUBIA_QT_EDITOR_PATH
    {"--imgui", "旧版 ImGui 编辑器"},
#else
    {"--editor", "编辑器（空场景）"},
#endif
    {"--runtime", "Runtime（空场景）"},
    {"--preparation-gallery", "资源准备展示"},
}};

void printLaunchOptions()
{
    std::cout << "\n  RubiaEngine 启动菜单\n\n";
    for (std::size_t i = 0; i < launchOptions.size(); ++i)
        std::cout << "  " << i + 1 << ". " << launchOptions[i].label << "  ("
                  << launchOptions[i].argument << ")\n";
#ifndef RUBIA_QT_EDITOR_PATH
    std::cout << "  0. 退出\n\n";
#endif
}

#ifndef RUBIA_QT_EDITOR_PATH
std::string_view chooseLaunchOption()
{
    printLaunchOptions();
    for (std::string input;;)
    {
        std::cout << "请选择 [0-3，回车默认 1]: " << std::flush;
        if (!std::getline(std::cin, input))
        {
            std::cout << '\n';
            return {};
        }
        const auto first = input.find_first_not_of(" \t\r");
        input = first == std::string::npos
                    ? "1"
                    : input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
        if (input == "0")
            return {};
        for (std::size_t i = 0; i < launchOptions.size(); ++i)
        {
            if (input == std::to_string(i + 1))
            {
                std::cout << "\n启动：" << launchOptions[i].label << "\n" << std::flush;
                return launchOptions[i].argument;
            }
        }
        std::cout << "无效选项，请输入 0 到 3。\n";
    }
}
#endif
} // namespace

int main(int argc, char** argv)
{
    try
    {
#ifdef RUBIA_QT_EDITOR_PATH
        const std::string_view option = argc == 1 ? "--editor" : argv[1];
        if (option == "--editor" &&
            (argc <= 2 || (argc == 3 && std::string_view(argv[2]) == "--empty")))
            return launchEditor(argv[0]);
#else
        const std::string_view option = argc == 1 ? chooseLaunchOption() : argv[1];
#endif
        if (option.empty())
            return EXIT_SUCCESS;
        if (option == "--help" || option == "-h")
        {
            printLaunchOptions();
#ifdef RUBIA_QT_EDITOR_PATH
            std::cout << "无参数或 --editor 默认启动 Qt 6 编辑器。\n";
#else
            std::cout << "无参数启动显示菜单。\n";
#endif
            return EXIT_SUCCESS;
        }
        // Keep the previous empty-scene aliases for command-line callers.
        const bool emptyAlias =
            argc == 3 && option == "--editor" && std::string_view(argv[2]) == "--empty";
        bool knownOption = option == "--empty";
        for (const auto& entry : launchOptions)
            knownOption |= option == entry.argument;
        if (!knownOption || (argc > 2 && !emptyAlias))
        {
            std::cerr << "无效启动参数。使用 --help 查看启动选项。\n";
            return EXIT_FAILURE;
        }

        if (option == "--preparation-gallery")
        {
            rubia::editor::PreparationGallery::run();
        }
        else if (option == "--editor" || option == "--imgui")
        {
            rubia::editor::EditorApp editor;
            editor.run();
        }
        else
        {
            rubia::editor::App app;
            app.run();
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "[FATAL] " << e.what() << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
