#pragma once
#include "render/GuiOverlay.hpp"
#include <memory>

struct ImGuiContext;
struct ImDrawData;

namespace rubia::integration::imgui
{
class GuiRendererBackend : public render::GuiOverlay
{
public:
    virtual void initialize(ImGuiContext*) = 0;
    // GPU work must be drained first.
    virtual void shutdown() noexcept = 0;
    virtual bool ready() const noexcept = 0;
    virtual void newFrame() = 0;
    // Font/texture uploads happen here, outside the active graphics pass.
    virtual void prepare(ImDrawData*) = 0;
    // Refresh from the backend's output source after presentation reconfiguration.
    // Requires idle; may rebuild the session.
    virtual void reconfigure() = 0;
};

class GuiPlatformBackend
{
public:
    virtual ~GuiPlatformBackend() = default;
    virtual void initialize(ImGuiContext*) = 0;
    virtual void shutdown() noexcept = 0;
    virtual void newFrame() = 0;
    virtual float contentScale() const = 0;
};
}
