# Only configured for runtime diagnostics.
add_library(rubia_imgui_layer STATIC GuiBackend.hpp ImGuiLayer.cpp ImGuiLayer.hpp)
add_library(Rubia::ImGuiLayer ALIAS rubia_imgui_layer)
target_include_directories(rubia_imgui_layer PUBLIC "${PROJECT_SOURCE_DIR}/integrations")
target_link_libraries(rubia_imgui_layer PUBLIC Rubia::Engine Rubia::ImGuiCore)

add_library(rubia_imgui_glfw_adapter STATIC GlfwGuiPlatform.cpp GlfwGuiPlatform.hpp)
add_library(Rubia::ImGuiGlfwAdapter ALIAS rubia_imgui_glfw_adapter)
target_link_libraries(rubia_imgui_glfw_adapter PUBLIC Rubia::ImGuiLayer PRIVATE Rubia::ImGuiGlfw)

add_library(rubia_imgui_vulkan_adapter STATIC VulkanGuiRenderer.cpp VulkanGuiRenderer.hpp)
add_library(Rubia::ImGuiVulkanAdapter ALIAS rubia_imgui_vulkan_adapter)
target_link_libraries(rubia_imgui_vulkan_adapter
    PUBLIC Rubia::ImGuiLayer Rubia::RendererVulkan PRIVATE Rubia::ImGuiVulkan)
