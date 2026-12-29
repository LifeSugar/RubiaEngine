#pragma once

#include "ContentLoadStatus.hpp"
#include "Extent2D.hpp"
#include "render/GuiOverlay.hpp"

namespace rubia::runtime
{

// Borrowed commands are consumed before the next draw or resize.
class DebugOverlay
{
public:
    virtual ~DebugOverlay() = default;
    virtual const render::GuiOverlay* draw(platform::Extent2D, const ContentLoadStatus&,
                                           std::size_t visibleDraws) = 0;
    virtual void reconfigure() = 0;
};

} // namespace rubia::runtime
