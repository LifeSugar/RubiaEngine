#include "panels/ConsolePanel.hpp"

#include "EditorTheme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string_view>

namespace rubia::editor
{
namespace
{

ImVec4 colorForLogLine(std::string_view line)
{
    if (line.find("error") != std::string_view::npos ||
        line.find("Error") != std::string_view::npos ||
        line.find("failed") != std::string_view::npos ||
        line.find("Failed") != std::string_view::npos)
    {
        return ImVec4(0.92f, 0.42f, 0.44f, 1.0f);
    }
    if (line.find("warning") != std::string_view::npos ||
        line.find("Warning") != std::string_view::npos)
    {
        return ImVec4(0.90f, 0.72f, 0.34f, 1.0f);
    }
    if (line.find("[OK]") != std::string_view::npos ||
        line.find("ready") != std::string_view::npos ||
        line.find("Ready") != std::string_view::npos)
    {
        return ImVec4(0.45f, 0.80f, 0.56f, 1.0f);
    }
    return ImGui::GetStyleColorVec4(ImGuiCol_Text);
}

} // namespace

void ConsoleLogBuffer::append(const char* text, std::size_t size)
{
    if (text == nullptr || size == 0)
    {
        return;
    }

    const std::lock_guard<std::mutex> lock(mutex_);
    if (size >= kMaximumCharacters)
    {
        text_.assign(text + (size - kMaximumCharacters), kMaximumCharacters);
    }
    else
    {
        const std::size_t required = text_.size() + size;
        if (required > kMaximumCharacters)
        {
            text_.erase(0, required - kMaximumCharacters);
        }
        text_.append(text, size);
    }
    ++revision_;
}

void ConsoleLogBuffer::clear()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    text_.clear();
    ++revision_;
}

std::string ConsoleLogBuffer::snapshot(uint64_t& revision) const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    revision = revision_;
    return text_;
}

ConsoleTeeStreamBuffer::ConsoleTeeStreamBuffer(
    std::streambuf* destination,
    ConsoleLogBuffer& log) noexcept
    : destination_(destination), log_(&log)
{
}

ConsoleTeeStreamBuffer::int_type ConsoleTeeStreamBuffer::overflow(int_type value)
{
    if (traits_type::eq_int_type(value, traits_type::eof()))
    {
        return traits_type::not_eof(value);
    }

    const char character = traits_type::to_char_type(value);
    log_->append(&character, 1);
    return destination_->sputc(character);
}

std::streamsize ConsoleTeeStreamBuffer::xsputn(const char* text, std::streamsize size)
{
    if (size <= 0)
    {
        return 0;
    }
    const std::size_t safeSize = static_cast<std::size_t>(size);
    log_->append(text, safeSize);
    return destination_->sputn(text, size);
}

int ConsoleTeeStreamBuffer::sync()
{
    return destination_->pubsync();
}

ConsolePanel::ConsolePanel()
    : coutCapture_(std::cout.rdbuf(), log_),
      clogCapture_(std::clog.rdbuf(), log_),
      cerrCapture_(std::cerr.rdbuf(), log_)
{
    previousCout_ = std::cout.rdbuf(&coutCapture_);
    previousClog_ = std::clog.rdbuf(&clogCapture_);
    previousCerr_ = std::cerr.rdbuf(&cerrCapture_);
}

ConsolePanel::~ConsolePanel()
{
    std::cout.flush();
    std::clog.flush();
    std::cerr.flush();
    std::cout.rdbuf(previousCout_);
    std::clog.rdbuf(previousClog_);
    std::cerr.rdbuf(previousCerr_);
}

void ConsolePanel::draw(bool* open)
{
    const bool visible = beginEditorWindow("Console", open);
    if (!visible)
    {
        ImGui::End();
        return;
    }

    // Compact single-row toolbar: Clear | Auto-scroll | Filter
    if (editorButton("Clear"))
    {
        log_.clear();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &autoScroll_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##ConsoleFilter", "Filter output...", filter_.data(), filter_.size());
    const ImGuiTextFilter filter(filter_.data());

    ImGui::Separator();

    uint64_t revision = 0;
    std::string snapshot = log_.snapshot(revision);
    const bool changed = revision != cachedRevision_;
    if (changed)
    {
        cachedText_ = std::move(snapshot);
        cachedRevision_ = revision;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));
    ImGui::BeginChild(
        "##ConsoleLog",
        ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PopStyleVar();

    ImGui::PushFont(editorFontMono(), 0.0f);
    if (cachedText_.empty())
    {
        ImGui::TextDisabled("No log messages");
    }
    else
    {
        const char* cursor = cachedText_.data();
        const char* const end = cursor + cachedText_.size();
        while (cursor < end)
        {
            const char* lineEnd = static_cast<const char*>(std::memchr(cursor, '\n', static_cast<std::size_t>(end - cursor)));
            if (!lineEnd)
            {
                lineEnd = end;
            }
            if (!filter.IsActive() || filter.PassFilter(cursor, lineEnd))
            {
                const std::string_view view(cursor, static_cast<std::size_t>(lineEnd - cursor));
                ImGui::PushStyleColor(ImGuiCol_Text, colorForLogLine(view));
                ImGui::TextUnformatted(cursor, lineEnd);
                ImGui::PopStyleColor();
            }
            cursor = lineEnd < end ? lineEnd + 1 : end;
        }
    }
    ImGui::PopFont();

    if (changed && autoScroll_)
    {
        ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndChild();
    ImGui::End();
}

} // namespace rubia::editor
