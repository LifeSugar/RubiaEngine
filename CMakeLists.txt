cmake_minimum_required(VERSION 3.23)

project(RubiaEngine VERSION 0.1.0 LANGUAGES CXX)

option(VK_RENDERER_USE_VMA "Use Vulkan Memory Allocator in renderer resources" ON)
option(RUBIA_BUILD_VULKAN "Build the Vulkan backend and its platform integration" ON)
set(_rubia_metal_default OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(_rubia_metal_default ON)
endif()
option(RUBIA_BUILD_METAL "Build Metal-cpp on macOS" ${_rubia_metal_default})
if(RUBIA_BUILD_METAL)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        message(FATAL_ERROR "RUBIA_BUILD_METAL currently requires macOS")
    endif()
    enable_language(OBJCXX)
endif()
option(RUBIA_BUILD_IMPORTERS "Build asset importers and shader tools" ON)
option(RUBIA_BUILD_APPS "Build the GLFW runtime and preparation gallery" ${RUBIA_BUILD_VULKAN})
option(RUBIA_ENABLE_IMGUI_DEBUG "Build the optional runtime diagnostics overlay" OFF)
if(RUBIA_ENABLE_IMGUI_DEBUG AND NOT RUBIA_BUILD_APPS)
    message(FATAL_ERROR "RUBIA_ENABLE_IMGUI_DEBUG requires RUBIA_BUILD_APPS")
endif()
option(RUBIA_ENABLE_GPU_TESTS "Register native Vulkan smoke tests" OFF)
option(RUBIA_BUILD_QT_EDITOR "Build RubiaEditor with Qt 6 Widgets" ${RUBIA_BUILD_APPS})
if(RUBIA_BUILD_QT_EDITOR AND NOT RUBIA_BUILD_IMPORTERS)
    message(FATAL_ERROR "RubiaEditor requires RUBIA_BUILD_IMPORTERS")
endif()
if(RUBIA_BUILD_APPS AND (NOT RUBIA_BUILD_VULKAN OR NOT RUBIA_BUILD_IMPORTERS))
    message(FATAL_ERROR "The current application requires RUBIA_BUILD_VULKAN and RUBIA_BUILD_IMPORTERS")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Keep build artifacts flat and easy to find:
#   <build>/bin/        - main application, runtime DLLs, assets
#   <build>/bin/tests/  - unit/integration/GPU test executables
#   <build>/lib/        - static libraries
function(rubia_set_output_dirs runtime_dir library_dir archive_dir)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${runtime_dir}" PARENT_SCOPE)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${library_dir}" PARENT_SCOPE)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${archive_dir}" PARENT_SCOPE)
    if(CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${CMAKE_BUILD_TYPE}" default_cfg_upper)
        foreach(cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${cfg}" cfg_upper)
            if(default_cfg_upper AND cfg_upper STREQUAL default_cfg_upper)
                set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg_upper} "${runtime_dir}" PARENT_SCOPE)
                set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${cfg_upper} "${library_dir}" PARENT_SCOPE)
                set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${cfg_upper} "${archive_dir}" PARENT_SCOPE)
            else()
                set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg_upper} "${runtime_dir}/${cfg}" PARENT_SCOPE)
                set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${cfg_upper} "${library_dir}/${cfg}" PARENT_SCOPE)
                set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${cfg_upper} "${archive_dir}/${cfg}" PARENT_SCOPE)
            endif()
        endforeach()
    endif()
endfunction()

rubia_set_output_dirs(
    "${CMAKE_BINARY_DIR}/bin"
    "${CMAKE_BINARY_DIR}/bin"
    "${CMAKE_BINARY_DIR}/lib"
)

include(Dependencies)
include(CTest)

add_library(rubia_project_options INTERFACE)
target_compile_features(rubia_project_options INTERFACE cxx_std_17)
target_compile_options(rubia_project_options INTERFACE
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
)

add_subdirectory(foundation)
add_subdirectory(engine)
add_subdirectory(rhi)
if(RUBIA_BUILD_IMPORTERS)
    add_subdirectory(importers)
endif()
if(RUBIA_BUILD_APPS)
    add_subdirectory(platform/glfw)
    add_subdirectory(integrations/vulkan_glfw)
endif()
add_subdirectory(renderer)
if(RUBIA_ENABLE_IMGUI_DEBUG)
    add_subdirectory(integrations/imgui)
endif()
if(RUBIA_BUILD_IMPORTERS)
    add_subdirectory(apps)
endif()
add_subdirectory(tests)
if(TARGET RubiaEditor)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT RubiaEditor)
    add_custom_target(run-editor COMMAND $<TARGET_FILE:RubiaEditor>
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" DEPENDS RubiaEditor USES_TERMINAL VERBATIM)
endif()

include(CheckRenderBoundaries)
rubia_check_render_boundaries()
