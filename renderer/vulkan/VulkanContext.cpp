#include "vulkan/VulkanContext.hpp"

#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace rubia::rhi::vulkan
{

VulkanContext::~VulkanContext()
{
    reset();
}

VulkanContext::VulkanContext(VulkanContext&& other) noexcept
    : borrowed_(std::exchange(other.borrowed_, false)),
      instance_(std::exchange(other.instance_, VK_NULL_HANDLE)),
      debugMessenger_(std::exchange(other.debugMessenger_, VK_NULL_HANDLE)),
      surface_(std::exchange(other.surface_, VK_NULL_HANDLE)),
      device_(std::move(other.device_)),
      validationLayersEnabled_(
          std::exchange(other.validationLayersEnabled_, false))
{
}

VulkanContext& VulkanContext::operator=(VulkanContext&& other) noexcept
{
    if (this != &other)
    {
        reset();
        borrowed_ = std::exchange(other.borrowed_, false);
        instance_ = std::exchange(other.instance_, VK_NULL_HANDLE);
        debugMessenger_ =
            std::exchange(other.debugMessenger_, VK_NULL_HANDLE);
        surface_ = std::exchange(other.surface_, VK_NULL_HANDLE);
        device_ = std::move(other.device_);
        validationLayersEnabled_ =
            std::exchange(other.validationLayersEnabled_, false);
    }
    return *this;
}

void VulkanContext::attach(VkInstance instance, VkSurfaceKHR surface, uint32_t apiVersion)
{
    if (!instance || !surface)
        throw std::invalid_argument("invalid external Vulkan instance or surface");
    VulkanContext replacement;
    replacement.borrowed_ = true;
    replacement.instance_ = instance;
    replacement.surface_ = surface;
    replacement.device_.create(instance, surface, false, apiVersion);
    *this = std::move(replacement);
}

void VulkanContext::create(const CreateInfo& createInfo, std::vector<const char*> extensions,
                           const SurfaceFactory& makeSurface)
{
    if (createInfo.enableValidationLayers &&
        !checkValidationLayerSupport(createInfo.validationLayers))
    {
        throw std::runtime_error(
            "validation layers requested, but not available");
    }

    VulkanContext replacement;

    VkApplicationInfo applicationInfo{};
    applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    applicationInfo.pApplicationName = createInfo.applicationName.c_str();
    applicationInfo.applicationVersion = createInfo.applicationVersion;
    applicationInfo.pEngineName = createInfo.engineName.c_str();
    applicationInfo.engineVersion = createInfo.engineVersion;
    applicationInfo.apiVersion = createInfo.apiVersion;

    if (createInfo.enableValidationLayers)
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
#if defined(__APPLE__)
    extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
#endif

    VkInstanceCreateInfo instanceCreateInfo{};
    instanceCreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceCreateInfo.pApplicationInfo = &applicationInfo;
    instanceCreateInfo.enabledExtensionCount =
        static_cast<uint32_t>(extensions.size());
    instanceCreateInfo.ppEnabledExtensionNames = extensions.data();
#if defined(__APPLE__)
    instanceCreateInfo.flags |=
        VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

    VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
    std::vector<const char*> validationLayerNames;
    if (createInfo.enableValidationLayers)
    {
        validationLayerNames.reserve(createInfo.validationLayers.size());
        for (const std::string& layerName : createInfo.validationLayers)
        {
            validationLayerNames.push_back(layerName.c_str());
        }
        instanceCreateInfo.enabledLayerCount =
            static_cast<uint32_t>(validationLayerNames.size());
        instanceCreateInfo.ppEnabledLayerNames =
            validationLayerNames.data();
        populateDebugMessengerCreateInfo(debugCreateInfo);
        instanceCreateInfo.pNext = &debugCreateInfo;
    }

    if (vkCreateInstance(
            &instanceCreateInfo,
            nullptr,
            &replacement.instance_) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create Vulkan instance");
    }

    if (createInfo.enableValidationLayers)
    {
        replacement.debugMessenger_ =
            createDebugMessenger(replacement.instance_);
    }

    replacement.surface_ = makeSurface(replacement.instance_);
    if (!replacement.surface_)
        throw std::runtime_error("failed to create Vulkan presentation surface");
    replacement.device_.create(
        replacement.instance_,
        replacement.surface_,
        createInfo.preferIntegratedGpu,
        createInfo.apiVersion);
    replacement.validationLayersEnabled_ =
        createInfo.enableValidationLayers;

    *this = std::move(replacement);
}

void VulkanContext::reset() noexcept
{
    device_.waitIdle();
    device_.reset();

    if (!borrowed_ && surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE)
    {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    surface_ = VK_NULL_HANDLE;

    if (debugMessenger_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE)
    {
        destroyDebugMessenger(instance_, debugMessenger_);
    }
    debugMessenger_ = VK_NULL_HANDLE;

    if (!borrowed_ && instance_ != VK_NULL_HANDLE)
    {
        vkDestroyInstance(instance_, nullptr);
    }
    instance_ = VK_NULL_HANDLE;
    borrowed_ = false;
    validationLayersEnabled_ = false;
}

void VulkanContext::waitIdle() const
{
    device_.waitIdle();
}

VulkanContext::operator bool() const noexcept
{
    return instance_ != VK_NULL_HANDLE &&
        surface_ != VK_NULL_HANDLE &&
        static_cast<bool>(device_);
}

bool VulkanContext::checkValidationLayerSupport(
    const std::vector<std::string>& validationLayers)
{
    uint32_t layerCount = 0;
    if (vkEnumerateInstanceLayerProperties(&layerCount, nullptr) != VK_SUCCESS)
    {
        return false;
    }

    std::vector<VkLayerProperties> availableLayers(layerCount);
    if (vkEnumerateInstanceLayerProperties(
            &layerCount,
            availableLayers.data()) != VK_SUCCESS)
    {
        return false;
    }

    for (const std::string& layerName : validationLayers)
    {
        bool found = false;
        for (const VkLayerProperties& layer : availableLayers)
        {
            if (std::strcmp(layerName.c_str(), layer.layerName) == 0)
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            return false;
        }
    }
    return true;
}

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanContext::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
    void*)
{
    const char* severity = "unknown";
    switch (messageSeverity)
    {
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
        severity = "verbose";
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
        severity = "info";
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
        severity = "warning";
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
        severity = "error";
        break;
    default:
        break;
    }

    std::cerr << "validation layer (" << severity << "): "
              << callbackData->pMessage << std::endl;
    return VK_FALSE;
}

void VulkanContext::populateDebugMessengerCreateInfo(
    VkDebugUtilsMessengerCreateInfoEXT& createInfo)
{
    createInfo = {};
    createInfo.sType =
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;
}

VkDebugUtilsMessengerEXT VulkanContext::createDebugMessenger(
    VkInstance instance)
{
    const auto createFunction =
        reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(
                instance,
                "vkCreateDebugUtilsMessengerEXT"));
    if (createFunction == nullptr)
    {
        throw std::runtime_error(
            "Vulkan debug utils extension is not available");
    }

    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    populateDebugMessengerCreateInfo(createInfo);
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    if (createFunction(
            instance,
            &createInfo,
            nullptr,
            &debugMessenger) != VK_SUCCESS)
    {
        throw std::runtime_error("failed to create Vulkan debug messenger");
    }
    return debugMessenger;
}

void VulkanContext::destroyDebugMessenger(
    VkInstance instance,
    VkDebugUtilsMessengerEXT debugMessenger) noexcept
{
    const auto destroyFunction =
        reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(
                instance,
                "vkDestroyDebugUtilsMessengerEXT"));
    if (destroyFunction != nullptr)
    {
        destroyFunction(instance, debugMessenger, nullptr);
    }
}

} // namespace rubia::rhi::vulkan
