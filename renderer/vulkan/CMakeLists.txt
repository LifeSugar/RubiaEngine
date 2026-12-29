# Vulkan application/Renderer integration above RHI.
add_library(rubia_renderer_vulkan STATIC
    VulkanFrameTargets.cpp
    VulkanFrameTargets.hpp
    PipelineDescriptionAdapter.cpp
    PipelineDescriptionAdapter.hpp
    DefaultPipelineFactory.cpp
    DefaultPipelineFactory.hpp
    VulkanViewportCapture.cpp
    VulkanGuiCommandContext.hpp
    VulkanRenderer.cpp
    VulkanRenderer.hpp
)
add_library(Rubia::RendererVulkan ALIAS rubia_renderer_vulkan)
target_link_libraries(rubia_renderer_vulkan
    PUBLIC
        Rubia::Renderer
        Rubia::RhiVulkan
)
