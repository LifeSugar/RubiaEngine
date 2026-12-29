#pragma once

#include "vulkan/Device.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace rubia::rhi::vulkan
{

/// Owns the device and optionally the instance / surface pair. No window toolkit dependency.
class VulkanContext final
{
public:
    /// Parameters used to initialize the Vulkan instance and device.
    struct CreateInfo
    {
        /// Application name reported to the Vulkan driver.
        std::string applicationName = "RubiaEngine";
        /// Application version reported to the Vulkan driver.
        uint32_t applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        /// Engine name reported to the Vulkan driver.
        std::string engineName = "Rubia";
        /// Engine version reported to the Vulkan driver.
        uint32_t engineVersion = VK_MAKE_VERSION(1, 0, 0);
        /// Highest Vulkan API version requested by the application.
        uint32_t apiVersion = VK_API_VERSION_1_3;
        /// Whether validation layers and debug messages are enabled.
        bool enableValidationLayers = false;
        /// Validation layers requested when validation is enabled.
        std::vector<std::string> validationLayers = {
            "VK_LAYER_KHRONOS_validation"
        };
        /// Whether physical-device selection should prefer an integrated GPU.
        bool preferIntegratedGpu = false;
    };

    /// Creates an empty Vulkan context.
    VulkanContext() = default;
    using SurfaceFactory = std::function<VkSurfaceKHR(VkInstance)>;
    /// Releases the device, surface, debug messenger, and instance.
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    /// Transfers ownership from another context.
    VulkanContext(VulkanContext&& other) noexcept;
    /// Replaces this context by taking ownership from another context.
    VulkanContext& operator=(VulkanContext&& other) noexcept;

    /// The factory is invoked synchronously. Ownership of its result transfers here.
    void create(const CreateInfo& createInfo, std::vector<const char*> extensions,
                const SurfaceFactory& makeSurface);
    /// Both borrowed handles must outlive this context, including all device work.
    void attach(VkInstance instance, VkSurfaceKHR surface, uint32_t apiVersion);
    /// Releases all owned Vulkan resources.
    void reset() noexcept;
    /// Waits until the logical device has no pending work.
    void waitIdle() const;

    /// Returns the active Vulkan instance.
    [[nodiscard]] VkInstance instance() const noexcept { return instance_; }
    /// Returns the window presentation surface.
    [[nodiscard]] VkSurfaceKHR surface() const noexcept { return surface_; }
    /// Returns mutable access to the selected logical device.
    [[nodiscard]] Device& device() noexcept { return device_; }
    /// Returns read-only access to the selected logical device.
    [[nodiscard]] const Device& device() const noexcept { return device_; }
    /// Returns whether validation layers are active.
    [[nodiscard]] bool validationLayersEnabled() const noexcept
    {
        return validationLayersEnabled_;
    }
    /// Returns whether the context is fully initialized.
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    /// Checks that every requested validation layer is available.
    [[nodiscard]] static bool checkValidationLayerSupport(
        const std::vector<std::string>& validationLayers);
    /// Writes validation messages to the diagnostic stream.
    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
        VkDebugUtilsMessageTypeFlagsEXT messageType,
        const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
        void* userData);
    /// Fills the standard debug-messenger creation parameters.
    static void populateDebugMessengerCreateInfo(
        VkDebugUtilsMessengerCreateInfoEXT& createInfo);
    /// Creates a debug messenger through the extension entry point.
    [[nodiscard]] static VkDebugUtilsMessengerEXT createDebugMessenger(
        VkInstance instance);
    /// Destroys a debug messenger through the extension entry point.
    static void destroyDebugMessenger(
        VkInstance instance,
        VkDebugUtilsMessengerEXT debugMessenger) noexcept;

    bool borrowed_ = false;
    VkInstance instance_ = VK_NULL_HANDLE;
    /// Optional validation-layer debug messenger.
    VkDebugUtilsMessengerEXT debugMessenger_ = VK_NULL_HANDLE;
    /// Presentation surface associated with the window.
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    /// Selected physical device, logical device, queues, and queue families.
    Device device_;
    /// Whether validation support was enabled at creation time.
    bool validationLayersEnabled_ = false;
};

} // namespace rubia::rhi::vulkan
