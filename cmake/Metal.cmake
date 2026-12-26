# Keep the Apple SDK and Objective-C++ out of the shared renderer and RHI.
find_library(RUBIA_METAL_FRAMEWORK Metal REQUIRED)
find_library(RUBIA_FOUNDATION_FRAMEWORK Foundation REQUIRED)
find_library(RUBIA_QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)

add_library(rubia_metal_cpp STATIC "${PROJECT_SOURCE_DIR}/rhi/metal/MetalCpp.cpp")
add_library(Rubia::MetalCpp ALIAS rubia_metal_cpp)
target_compile_features(rubia_metal_cpp PUBLIC cxx_std_17)
target_include_directories(rubia_metal_cpp SYSTEM PUBLIC
    "${PROJECT_SOURCE_DIR}/third_party/metal-cpp")
target_link_libraries(rubia_metal_cpp PUBLIC
    "${RUBIA_METAL_FRAMEWORK}"
    "${RUBIA_FOUNDATION_FRAMEWORK}"
    "${RUBIA_QUARTZCORE_FRAMEWORK}")

if(NOT RUBIA_ENABLE_IMGUI_DEBUG)
    return()
endif()
find_library(RUBIA_APPKIT_FRAMEWORK AppKit REQUIRED)
add_library(rubia_imgui_metal STATIC "${IMGUI_DIR}/backends/imgui_impl_metal.mm")
add_library(Rubia::ImGuiMetal ALIAS rubia_imgui_metal)
set_target_properties(rubia_imgui_metal PROPERTIES OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED YES)
target_include_directories(rubia_imgui_metal PUBLIC "${IMGUI_DIR}/backends")
target_compile_definitions(rubia_imgui_metal PUBLIC IMGUI_IMPL_METAL_CPP)
# Keep Objective-C ownership local to the adapter. Metal-cpp uses C++ RAII.
target_compile_options(rubia_imgui_metal PRIVATE -fobjc-arc)
target_link_libraries(rubia_imgui_metal
    PUBLIC Rubia::MetalCpp Rubia::ImGuiCore
    PRIVATE "${RUBIA_APPKIT_FRAMEWORK}")
