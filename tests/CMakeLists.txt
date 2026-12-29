if(NOT BUILD_TESTING)
    return()
endif()

rubia_set_output_dirs(
    "${CMAKE_BINARY_DIR}/bin/tests"
    "${CMAKE_BINARY_DIR}/bin/tests"
    "${CMAKE_BINARY_DIR}/lib"
)

if(WIN32 AND RUBIA_BUILD_IMPORTERS)
    if(CMAKE_CONFIGURATION_TYPES AND CMAKE_BUILD_TYPE)
        set(_test_runtime_dir "$<IF:$<CONFIG:${CMAKE_BUILD_TYPE}>,${CMAKE_BINARY_DIR}/bin/tests,${CMAKE_BINARY_DIR}/bin/tests/$<CONFIG>>")
    elseif(CMAKE_CONFIGURATION_TYPES)
        set(_test_runtime_dir "${CMAKE_BINARY_DIR}/bin/tests/$<CONFIG>")
    else()
        set(_test_runtime_dir "${CMAKE_BINARY_DIR}/bin/tests")
    endif()
    add_custom_target(rubia_test_runtime_deps
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_test_runtime_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Slang::Compiler>" "${_test_runtime_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:KTX::ktx>" "${_test_runtime_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:zstd::libzstd_shared>" "${_test_runtime_dir}"
        COMMENT "Staging test runtime DLLs"
    )
endif()

if(RUBIA_BUILD_METAL)
    add_executable(metal_dependency_tests metal/MetalDependencyTests.cpp)
    target_link_libraries(metal_dependency_tests PRIVATE Rubia::MetalCpp)
    if(RUBIA_ENABLE_IMGUI_DEBUG)
        target_compile_definitions(metal_dependency_tests PRIVATE RUBIA_ENABLE_IMGUI_DEBUG)
        target_link_libraries(metal_dependency_tests PRIVATE Rubia::ImGuiMetal)
    endif()
    add_test(NAME metal-dependency-test COMMAND metal_dependency_tests)
    set_tests_properties(metal-dependency-test PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()

if(RUBIA_ENABLE_GPU_TESTS AND NOT RUBIA_BUILD_APPS AND NOT (RUBIA_BUILD_QT_EDITOR AND RUBIA_BUILD_VULKAN))
    message(FATAL_ERROR "GPU smoke tests require a Vulkan application")
endif()

if(RUBIA_BUILD_APPS)
    add_library(rubia_smoke_tests STATIC
        integration/PreparationGalleryTests.cpp
        integration/EditorAssetImportTests.cpp
        integration/AppSmokeTests.cpp
        integration/AppStartupTests.cpp
        vulkan/AssetPreparationTests.cpp
        vulkan/VulkanUploadTests.cpp
        vulkan/VulkanUploadTests.hpp
        integration/AppSmokeTests.hpp
    )
    target_include_directories(rubia_smoke_tests PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/integration"
        "${CMAKE_CURRENT_SOURCE_DIR}/vulkan"
    )
    target_link_libraries(rubia_smoke_tests
        PUBLIC
            Rubia::AppRuntime
            Rubia::PreparationGallery
            rubia_project_options
        PRIVATE
            Rubia::VulkanApplicationBackend
            glfw
            KTX::ktx
    )

    target_compile_definitions(rubia_smoke_tests PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

    add_executable(RubiaIntegrationTests integration/main.cpp)
    target_link_libraries(RubiaIntegrationTests PRIVATE rubia_smoke_tests)
    add_custom_command(TARGET RubiaIntegrationTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/Assets" "$<TARGET_FILE_DIR:RubiaIntegrationTests>/assets")
    if(TARGET rubia_test_runtime_deps)
        add_dependencies(RubiaIntegrationTests rubia_test_runtime_deps)
    endif()
endif()

if(RUBIA_BUILD_IMPORTERS)
    add_executable(editor_core_tests unit/EditorCoreTests.cpp)
    target_link_libraries(editor_core_tests PRIVATE Rubia::EditorCore)
    target_compile_definitions(editor_core_tests PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    if(TARGET rubia_test_runtime_deps)
        add_dependencies(editor_core_tests rubia_test_runtime_deps)
    endif()
    add_test(NAME editor-core-test COMMAND editor_core_tests)
    set_tests_properties(editor-core-test PROPERTIES TIMEOUT 15)
    add_executable(shader_compiler_tests unit/ShaderCompilerTests.cpp)
    target_link_libraries(shader_compiler_tests PRIVATE Rubia::Importers Rubia::Rhi)
    target_include_directories(shader_compiler_tests PRIVATE "${PROJECT_SOURCE_DIR}/rhi")
    if(TARGET rubia_test_runtime_deps)
        add_dependencies(shader_compiler_tests rubia_test_runtime_deps)
    endif()
    target_compile_definitions(shader_compiler_tests PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    add_test(NAME shader-compiler-test COMMAND shader_compiler_tests)
    set_tests_properties(shader-compiler-test PROPERTIES TIMEOUT 120)
endif()
add_executable(math_tests unit/MathTests.cpp)
target_link_libraries(math_tests PRIVATE Rubia::Engine rubia_project_options)
add_test(NAME math-test COMMAND math_tests)
add_executable(asset_revision_tests unit/AssetRevisionTests.cpp)
target_link_libraries(asset_revision_tests PRIVATE Rubia::Engine rubia_project_options)
add_test(NAME asset-revision-test COMMAND asset_revision_tests)
add_executable(shader_program_tests unit/ShaderProgramTests.cpp)
target_link_libraries(shader_program_tests PRIVATE Rubia::Engine rubia_project_options)
add_test(NAME shader-program-test COMMAND shader_program_tests)
add_executable(material_pipeline_tests unit/MaterialPipelineCompilerTests.cpp)
target_link_libraries(material_pipeline_tests PRIVATE Rubia::Renderer)
add_test(NAME material-pipeline-test COMMAND material_pipeline_tests)
add_executable(pipeline_library_tests unit/PipelineLibraryTests.cpp)
target_link_libraries(pipeline_library_tests PRIVATE Rubia::Renderer)
add_test(NAME pipeline-library-test COMMAND pipeline_library_tests)
add_executable(resource_preparation_cpu_tests unit/ResourcePreparationCpuTests.cpp)
target_link_libraries(resource_preparation_cpu_tests PRIVATE Rubia::Renderer)
add_test(NAME resource-preparation-cpu-test COMMAND resource_preparation_cpu_tests)
add_executable(camera_clip_space_tests unit/CameraClipSpaceTests.cpp)
target_link_libraries(camera_clip_space_tests PRIVATE Rubia::Renderer)
add_test(NAME camera-clip-space-test COMMAND camera_clip_space_tests)
add_executable(frame_scheduler_tests unit/FrameSchedulerTests.cpp)
target_link_libraries(frame_scheduler_tests PRIVATE Rubia::Renderer)
add_test(NAME frame-scheduler-test COMMAND frame_scheduler_tests)
add_executable(presentation_frame_tests unit/PresentationFrameTests.cpp)
target_link_libraries(presentation_frame_tests PRIVATE Rubia::Renderer)
add_test(NAME presentation-frame-test COMMAND presentation_frame_tests)
add_executable(frame_pipeline_tests unit/FramePipelineTests.cpp)
target_link_libraries(frame_pipeline_tests PRIVATE Rubia::Renderer)
add_test(NAME frame-pipeline-test COMMAND frame_pipeline_tests)
if(RUBIA_BUILD_APPS)
    add_executable(app_backend_tests integration/AppBackendTests.cpp)
    target_link_libraries(app_backend_tests PRIVATE Rubia::AppRuntime glfw)
    add_test(NAME app-backend-test COMMAND app_backend_tests)
    set_tests_properties(app-backend-test PROPERTIES TIMEOUT 30)
    if(TARGET rubia_test_runtime_deps)
        add_dependencies(app_backend_tests rubia_test_runtime_deps)
    endif()
    add_test(NAME runtime-rejects-legacy-editor COMMAND VulkanApp --imgui)
    set_tests_properties(runtime-rejects-legacy-editor PROPERTIES WILL_FAIL TRUE TIMEOUT 5)
    if(RUBIA_ENABLE_IMGUI_DEBUG)
        add_executable(gui_layer_tests unit/GuiLayerTests.cpp)
        target_link_libraries(gui_layer_tests PRIVATE Rubia::ImGuiLayer)
        add_test(NAME gui-layer-test COMMAND gui_layer_tests)
    else()
        add_test(NAME runtime-rejects-disabled-overlay COMMAND VulkanApp --runtime --debug-overlay)
        set_tests_properties(runtime-rejects-disabled-overlay PROPERTIES WILL_FAIL TRUE TIMEOUT 5)
    endif()
    add_test(NAME asset-smoke-test
        COMMAND RubiaIntegrationTests --asset-test
    )
    set_tests_properties(asset-smoke-test PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:RubiaIntegrationTests>"
    )
    if(RUBIA_ENABLE_GPU_TESTS)
        add_executable(vulkan_presentation_tests vulkan/VulkanPresentationTests.cpp)
        target_link_libraries(vulkan_presentation_tests PRIVATE Rubia::RendererVulkan Rubia::VulkanGlfw Rubia::PlatformGlfw glfw)
        add_test(NAME vulkan-presentation-test COMMAND vulkan_presentation_tests)
        set_tests_properties(vulkan-presentation-test PROPERTIES
            FAIL_REGULAR_EXPRESSION "validation layer [(]error[)]|Validation Error"
            RUN_SERIAL TRUE TIMEOUT 60)
        if(NOT Vulkan_GLSLC_EXECUTABLE)
            message(FATAL_ERROR "GPU pipeline tests require the Vulkan SDK glslc compiler")
        endif()
        set(pipeline_test_spirv)
        foreach(shader pipeline_state.vert pipeline_state.frag draw_list.vert draw_list.frag draw_list_alternate.frag)
            set(source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}")
            set(output "${CMAKE_CURRENT_BINARY_DIR}/shaders/${shader}.spv")
            add_custom_command(OUTPUT "${output}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
                COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=vulkan1.0 "${source}" -o "${output}"
                DEPENDS "${source}" VERBATIM)
            list(APPEND pipeline_test_spirv "${output}")
        endforeach()
        add_custom_target(pipeline_test_shaders DEPENDS ${pipeline_test_spirv})
        add_dependencies(rubia_smoke_tests pipeline_test_shaders)
        target_sources(rubia_smoke_tests PRIVATE vulkan/GraphicsPipelineTests.cpp vulkan/GraphicsPipelineCacheTests.cpp vulkan/VulkanDrawListTests.cpp vulkan/PipelinePreparationTests.cpp)
        target_compile_definitions(rubia_smoke_tests PRIVATE
            RUBIA_PIPELINE_STATE_TESTS
            RUBIA_PIPELINE_TEST_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders")
        add_test(NAME startup-smoke-test COMMAND RubiaIntegrationTests --startup-test)
        add_test(NAME runtime-smoke-test COMMAND RubiaIntegrationTests --render-test)
        add_test(NAME offscreen-render-test COMMAND RubiaIntegrationTests --offscreen-test)
        add_test(NAME preparation-gallery-test COMMAND RubiaIntegrationTests --preparation-gallery-test)
        add_test(NAME editor-assets-test COMMAND RubiaIntegrationTests --editor-assets-test)
        if(RUBIA_ENABLE_IMGUI_DEBUG)
            target_compile_definitions(rubia_smoke_tests PRIVATE RUBIA_ENABLE_IMGUI_DEBUG)
            target_link_libraries(rubia_smoke_tests PRIVATE Rubia::ImGuiCore)
            add_test(NAME runtime-overlay-test COMMAND RubiaIntegrationTests --overlay-test)
            set_tests_properties(runtime-overlay-test PROPERTIES
                WORKING_DIRECTORY "$<TARGET_FILE_DIR:RubiaIntegrationTests>"
                FAIL_REGULAR_EXPRESSION "validation layer [(]error[)]|Validation Error"
                RUN_SERIAL TRUE TIMEOUT 180)
        endif()
        set_tests_properties(preparation-gallery-test startup-smoke-test runtime-smoke-test offscreen-render-test editor-assets-test
            PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:RubiaIntegrationTests>"
            FAIL_REGULAR_EXPRESSION "validation layer [(]error[)]|Validation Error"
            RUN_SERIAL TRUE TIMEOUT 180)
    endif()
endif()
