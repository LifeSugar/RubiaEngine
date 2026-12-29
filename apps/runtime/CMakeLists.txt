# The application host remains the composition root for concrete backends.
add_library(rubia_application_vulkan STATIC
    backend/VulkanApplicationBackend.cpp
    backend/VulkanApplicationBackend.hpp
)
add_library(Rubia::VulkanApplicationBackend ALIAS rubia_application_vulkan)
target_include_directories(rubia_application_vulkan PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rubia_application_vulkan PUBLIC
    Rubia::RendererVulkan Rubia::PlatformGlfw
    PRIVATE Rubia::VulkanGlfw)

add_library(rubia_runtime STATIC
    App.cpp App.hpp AppFrameLoop.cpp AppContentLoading.cpp AppResize.cpp
    ContentLoadStatus.hpp DebugOverlay.hpp backend/ApplicationBackend.hpp
)
add_library(Rubia::AppRuntime ALIAS rubia_runtime)
target_include_directories(rubia_runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/../generated")
target_link_libraries(rubia_runtime
    PUBLIC Rubia::EditorCore Rubia::PlatformGlfw Rubia::Renderer rubia_project_options
    PRIVATE Rubia::VulkanApplicationBackend glfw)
if(RUBIA_ENABLE_IMGUI_DEBUG)
    target_sources(rubia_runtime PRIVATE ImGuiDebugOverlay.cpp)
    target_compile_definitions(rubia_runtime PRIVATE RUBIA_ENABLE_IMGUI_DEBUG)
    target_link_libraries(rubia_runtime PRIVATE
        Rubia::ImGuiLayer Rubia::ImGuiVulkanAdapter Rubia::ImGuiGlfwAdapter)
endif()

add_library(rubia_preparation_gallery STATIC
    gallery/GalleryContent.cpp
    gallery/GalleryContent.hpp
    gallery/PreparationGallery.cpp
    gallery/PreparationGallery.hpp
)
add_library(Rubia::PreparationGallery ALIAS rubia_preparation_gallery)
target_link_libraries(rubia_preparation_gallery PUBLIC Rubia::AppRuntime)
target_compile_definitions(rubia_preparation_gallery PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

add_executable(VulkanApp main.cpp)
if(TARGET RubiaEditor)
    add_dependencies(VulkanApp RubiaEditor)
    target_compile_definitions(VulkanApp PRIVATE RUBIA_QT_EDITOR_PATH="$<TARGET_FILE:RubiaEditor>")
endif()
target_link_libraries(VulkanApp PRIVATE Rubia::PreparationGallery)
if(WIN32)
    enable_language(RC)
    set(RUBIA_DESCRIPTION "Rubia Engine Runtime")
    configure_file(../RubiaEngine.rc.in generated/RubiaEngine.rc @ONLY)
    target_sources(VulkanApp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/RubiaEngine.rc")
endif()

# Runtime content is copied as one coherent tree, matching the source layout.
add_custom_command(TARGET VulkanApp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/Assets"
            "$<TARGET_FILE_DIR:VulkanApp>/assets"
    COMMENT "Copying runtime assets"
)

# KTX is a shared vcpkg dependency on Windows. Keep its runtime dependencies
# beside the executable so launches and smoke tests do not depend on PATH.
if(WIN32)
    add_custom_command(TARGET VulkanApp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Slang::Compiler>" "$<TARGET_FILE_DIR:VulkanApp>")
    add_custom_command(TARGET VulkanApp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:KTX::ktx>"
                "$<TARGET_FILE_DIR:VulkanApp>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:zstd::libzstd_shared>"
                "$<TARGET_FILE_DIR:VulkanApp>"
        COMMENT "Copying KTX runtime dependencies"
    )
endif()
