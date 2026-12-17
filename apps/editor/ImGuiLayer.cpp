#include "ImGuiLayer.hpp"
#include "EditorTheme.hpp"


#include <imgui.h>

#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace rubia::editor
{
namespace
{

void mergeCjkFallback(ImGuiIO& io, float size, bool bold)
{
    const char* windowsDirectory = std::getenv("WINDIR");
    const std::filesystem::path winRoot =
        windowsDirectory ? std::filesystem::path(windowsDirectory) / "Fonts" : std::filesystem::path{};

    const std::filesystem::path candidates[] = {
        winRoot.empty() ? std::filesystem::path{} : winRoot / (bold ? "msyhbd.ttc" : "msyh.ttc"),
        winRoot.empty() ? std::filesystem::path{} : winRoot / "msyh.ttc",
        "/System/Library/Fonts/PingFang.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"};

    ImFontConfig mergeConfig;
    mergeConfig.MergeMode = true;
    mergeConfig.Flags |= ImFontFlags_NoLoadError;
    mergeConfig.FontNo = 0;

    for (const auto& path : candidates)
    {
        std::error_code error;
        if (path.empty() || !std::filesystem::is_regular_file(path, error))
        {
            continue;
        }
        if (io.Fonts->AddFontFromFileTTF(path.u8string().c_str(), size, &mergeConfig))
        {
            return;
        }
    }
}

ImFont* loadFirstAvailableFont(ImGuiIO& io,
                               const char* debugName,
                               float size,
                               const std::filesystem::path* candidates,
                               std::size_t count,
                               bool mergeCjk,
                               bool boldCjk = false)
{
    ImFontConfig config;
    config.Flags |= ImFontFlags_NoLoadError;
    std::snprintf(config.Name, sizeof(config.Name), "%s", debugName);

    for (std::size_t i = 0; i < count; ++i)
    {
        std::error_code error;
        if (candidates[i].empty() || !std::filesystem::is_regular_file(candidates[i], error))
        {
            continue;
        }
        if (ImFont* font = io.Fonts->AddFontFromFileTTF(candidates[i].u8string().c_str(), size, &config))
        {
            if (mergeCjk)
            {
                mergeCjkFallback(io, size, boldCjk);
            }
            return font;
        }
    }
    return nullptr;
}

void loadEditorFont(ImGuiIO& io)
{
    constexpr float kUiFontSize = 13.5f;
    constexpr float kMonoFontSize = 12.5f;

    const char* windowsDirectory = std::getenv("WINDIR");
    const std::filesystem::path winFonts =
        windowsDirectory ? std::filesystem::path(windowsDirectory) / "Fonts" : std::filesystem::path{};

    // 1. Primary compact UI sans-serif (Regular)
    const std::filesystem::path uiRegularCandidates[] = {
        winFonts.empty() ? std::filesystem::path{} : winFonts / "segoeui.ttf",
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
    io.FontDefault = loadFirstAvailableFont(
        io, "Rubia UI", kUiFontSize, uiRegularCandidates, std::size(uiRegularCandidates), true, false);

    if (!io.FontDefault)
    {
        ImFontConfig fallbackConfig;
        fallbackConfig.SizePixels = kUiFontSize;
        std::snprintf(fallbackConfig.Name, sizeof(fallbackConfig.Name), "Rubia UI");
        io.FontDefault = io.Fonts->AddFontDefault(&fallbackConfig);
    }

    // 2. SemiBold weight for section headers, active tabs, and brand chrome
    const std::filesystem::path uiBoldCandidates[] = {
        winFonts.empty() ? std::filesystem::path{} : winFonts / "seguisb.ttf",
        winFonts.empty() ? std::filesystem::path{} : winFonts / "segoeuib.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"};
    static_cast<void>(loadFirstAvailableFont(
        io, "Rubia Bold", kUiFontSize, uiBoldCandidates, std::size(uiBoldCandidates), true, true));

    // 3. Tabular monospace for numeric readouts, transform values, and console logs
    const std::filesystem::path relativeMonoPath = "assets/fonts/FiraCode/FiraCode-Regular.ttf";
    const std::filesystem::path monoCandidates[] = {
        relativeMonoPath,
        std::filesystem::path(PROJECT_SOURCE_DIR) / relativeMonoPath,
        winFonts.empty() ? std::filesystem::path{} : winFonts / "consola.ttf"};
    static_cast<void>(loadFirstAvailableFont(
        io, "Rubia Mono", kMonoFontSize, monoCandidates, std::size(monoCandidates), true, false));
}

} // namespace

ImGuiLayer::ImGuiLayer(CreateInfo createInfo)
{
    create(std::move(createInfo));
}

ImGuiLayer::~ImGuiLayer()
{
    reset();
}

void ImGuiLayer::create(CreateInfo createInfo)
{
    if (!createInfo.platform || !createInfo.renderer)
        throw std::invalid_argument("ImGuiLayer requires platform and renderer backends");

    reset();
    platformBackend_ = std::move(createInfo.platform);
    rendererBackend_ = std::move(createInfo.renderer);
    iniFilename_ = createInfo.iniFilename;

    try
    {
        IMGUI_CHECKVERSION();
        imguiContext_ = ImGui::CreateContext();
        makeContextCurrent();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        if (createInfo.enableDocking)
        {
            io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        }
        io.IniFilename = iniFilename_.empty()
            ? nullptr
            : iniFilename_.c_str();
        applyEditorTheme(themeSettings_);
        loadEditorFont(io);

        platformBackend_->initialize(imguiContext_);
        platformBackendInitialized_ = true;
        const float contentScale = platformBackend_->contentScale();
        if (contentScale > 0.0f && contentScale != 1.0f)
        {
            ImGui::GetStyle().ScaleAllSizes(contentScale);
            ImGui::GetStyle().FontScaleDpi = contentScale;
        }

        rendererBackend_->initialize(imguiContext_);
    }
    catch (...)
    {
        reset();
        throw;
    }
}

void ImGuiLayer::reset() noexcept
{
    makeContextCurrent();
    if (rendererBackend_) rendererBackend_->shutdown();
    rendererBackend_.reset();

    if (platformBackendInitialized_)
    {
        platformBackend_->shutdown();
        platformBackendInitialized_ = false;
    }
    platformBackend_.reset();
    if (imguiContext_ != nullptr)
    {
        ImGui::DestroyContext(imguiContext_);
        imguiContext_ = nullptr;
    }

    iniFilename_.clear();
}

void ImGuiLayer::beginFrame()
{
    if (!*this)
    {
        throw std::logic_error("cannot begin an uninitialized ImGui frame");
    }

    makeContextCurrent();
    rendererBackend_->newFrame();
    platformBackend_->newFrame();
    ImGui::NewFrame();
}

const render::GuiOverlay* ImGuiLayer::endFrame()
{
    if (!*this)
    {
        throw std::logic_error("cannot end an uninitialized ImGui frame");
    }

    makeContextCurrent();
    ImGui::Render();
    rendererBackend_->prepare(ImGui::GetDrawData());
    return rendererBackend_.get();
}

void ImGuiLayer::reconfigureRenderer()
{
    if (!*this) throw std::logic_error("cannot reconfigure an uninitialized GUI layer");
    makeContextCurrent();
    rendererBackend_->reconfigure();
}

integration::imgui::GuiRendererBackend& ImGuiLayer::rendererBackend()
{
    if (!*this) throw std::logic_error("GUI renderer backend is unavailable");
    return *rendererBackend_;
}

ImGuiLayer::operator bool() const noexcept
{
    return imguiContext_ && platformBackendInitialized_ && rendererBackend_ && rendererBackend_->ready();
}

void ImGuiLayer::makeContextCurrent() const noexcept
{
    if (imguiContext_ != nullptr)
    {
        ImGui::SetCurrentContext(imguiContext_);
    }
}

} // namespace rubia::editor
