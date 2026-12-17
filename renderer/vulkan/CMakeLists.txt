# Primitive GPU implementation. It must build without Engine, Renderer, a window
# toolkit, or GUI libraries. Native headers are intentionally exposed only here.
add_library(rubia_rhi_vulkan STATIC
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPresentation.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPresentation.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanResourceDevice.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanResourceDevice.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPipelineDevice.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPipelineDevice.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/PipelineNativeDescription.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/PipelineNativeDescription.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/PipelineConversions.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanCommandEncoder.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPass.hpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanCommandEncoder.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanPass.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanRenderEncoder.cpp
    ${PROJECT_SOURCE_DIR}/rhi/vulkan/VulkanRenderEncoder.hpp
    Buffer.cpp
    Buffer.hpp
    CommandPool.cpp
    CommandPool.hpp
    DescriptorPool.cpp
    DescriptorPool.hpp
    DescriptorSetLayout.cpp
    DescriptorSetLayout.hpp
    Device.cpp
    Device.hpp
    Fence.cpp
    Fence.hpp
    Framebuffer.cpp
    Framebuffer.hpp
    FrameContext.cpp
    FrameContext.hpp
    GraphicsPipeline.cpp
    GraphicsPipeline.hpp
    GraphicsPipelineState.hpp
    PipelineKeyData.hpp
    GraphicsPipelineKey.cpp
    GraphicsPipelineKey.hpp
    GraphicsPipelineCache.cpp
    GraphicsPipelineCache.hpp
    Image.cpp
    Image.hpp
    ImageView.cpp
    ImageView.hpp
    RenderPass.cpp
    RenderPass.hpp
    RenderTarget.cpp
    RenderTarget.hpp
    Sampler.cpp
    Sampler.hpp
    Semaphore.cpp
    Semaphore.hpp
    Swapchain.cpp
    Swapchain.hpp
    SwapchainResources.cpp
    SwapchainResources.hpp
    "${PROJECT_SOURCE_DIR}/rhi/vulkan/SpirvCode.hpp"
    UploadValidation.cpp
    UploadValidation.hpp
    UploadContext.cpp
    UploadContext.hpp
    VulkanUploadTypes.hpp
    VulkanUploadService.hpp
    VulkanUploadService.cpp
    VulkanMemoryConfig.hpp
    VmaImplementation.cpp
)
add_library(Rubia::RhiVulkan ALIAS rubia_rhi_vulkan)
target_include_directories(rubia_rhi_vulkan PUBLIC
    "${PROJECT_SOURCE_DIR}/renderer"
    "${PROJECT_SOURCE_DIR}/rhi"
    "${PROJECT_SOURCE_DIR}/rhi/vulkan"
)
target_compile_definitions(rubia_rhi_vulkan PUBLIC
    VK_RENDERER_USE_VMA=$<BOOL:${VK_RENDERER_USE_VMA}>
)
target_link_libraries(rubia_rhi_vulkan PUBLIC
    Rubia::Rhi
    Vulkan::Vulkan
    VulkanMemoryAllocator
    rubia_project_options
)

# Vulkan application/Renderer integration above RHI.
add_library(rubia_renderer_vulkan STATIC
    PipelineDescriptionAdapter.cpp
    PipelineDescriptionAdapter.hpp
    DefaultPipelineFactory.cpp
    DefaultPipelineFactory.hpp
    VulkanViewportCapture.cpp
    VulkanContext.cpp
    VulkanContext.hpp
    VulkanGuiCommandContext.hpp
    VulkanRenderer.cpp
    VulkanRenderer.hpp
)
add_library(Rubia::RendererVulkan ALIAS rubia_renderer_vulkan)
target_link_libraries(rubia_renderer_vulkan
    PUBLIC
        Rubia::Renderer
        Rubia::RhiVulkan
        Rubia::PlatformGlfw
    PRIVATE
        Rubia::VulkanGlfw
)
