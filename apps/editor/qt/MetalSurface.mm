#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>

#include "vulkan/VulkanContext.hpp"
#include <vulkan/vulkan_metal.h>

#include <QWindow>
#include <stdexcept>

namespace rubia::editor::qt
{
// Qt's macOS distribution may omit QVulkanInstance. Ask Qt for a Metal
// surface and let MoltenVK present directly to the QWindow's backing layer.
std::function<void()> createMetalSurface(QWindow& window, rhi::vulkan::VulkanContext& context)
{
    NSView* view = reinterpret_cast<NSView*>(window.winId());
    if (!view)
        throw std::runtime_error("Qt did not create the native viewport");
    view.wantsLayer = YES;
    CAMetalLayer* layer = nil;
    if ([view.layer isKindOfClass:[CAMetalLayer class]])
        layer = static_cast<CAMetalLayer*>(view.layer);
    else
    {
        // Some Qt builds give embedded windows a regular backing layer.
        // Leave that layer under Qt ownership and install a resizable child.
        layer = [CAMetalLayer layer];
        layer.frame = view.layer.bounds;
        layer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
        [view.layer addSublayer:layer];
    }
    auto resize = [layer, &window]
    {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        layer.contentsScale = window.devicePixelRatio();
        const auto pixels = window.size() * window.devicePixelRatio();
        layer.drawableSize = CGSizeMake(pixels.width(), pixels.height());
        [CATransaction commit];
    };
    resize();
    rhi::vulkan::VulkanContext::CreateInfo options;
    options.enableValidationLayers = qEnvironmentVariableIsSet("RUBIA_QT_VALIDATION");
    context.create(options, {VK_KHR_SURFACE_EXTENSION_NAME, VK_EXT_METAL_SURFACE_EXTENSION_NAME},
                   [layer](VkInstance instance)
                   {
                       auto create = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(
                           vkGetInstanceProcAddr(instance, "vkCreateMetalSurfaceEXT"));
                       VkMetalSurfaceCreateInfoEXT info{};
                       info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
                       info.pLayer = layer;
                       VkSurfaceKHR result = VK_NULL_HANDLE;
                       if (!create || create(instance, &info, nullptr, &result) != VK_SUCCESS)
                           throw std::runtime_error("Cannot create the MoltenVK surface");
                       return result;
                   });
    return resize;
}
} // namespace rubia::editor::qt
