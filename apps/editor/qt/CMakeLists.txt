# A checkout-local SDK is convenient when several Qt versions coexist.
# Explicit toolchain, Qt6_ROOT and Qt6_DIR selections take precedence.
if(NOT Qt6_ROOT AND NOT DEFINED ENV{Qt6_ROOT} AND NOT Qt6_DIR)
    file(GLOB _local_sdks "${PROJECT_SOURCE_DIR}/build/qt-sdk/*/*/lib/cmake/Qt6/Qt6Config.cmake")
    list(SORT _local_sdks COMPARE NATURAL ORDER DESCENDING)
    foreach(_sdk IN LISTS _local_sdks)
        get_filename_component(_prefix "${_sdk}/../../../.." ABSOLUTE)
        list(APPEND CMAKE_PREFIX_PATH "${_prefix}")
    endforeach()
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)

add_library(rubia_editor_qt STATIC
    Workspace.cpp Workspace.hpp
    SceneFile.cpp SceneFile.hpp
    AssetDialogs.cpp AssetDialogs.hpp
    MaterialSwatch.cpp MaterialSwatch.hpp
    Theme.cpp Theme.hpp
    MainWindow.cpp MainWindow.hpp
    Viewport.cpp Viewport.hpp
    Inspector.cpp Inspector.hpp
    Browser.cpp Browser.hpp
)
add_library(Rubia::EditorQt ALIAS rubia_editor_qt)
set_target_properties(rubia_editor_qt PROPERTIES AUTOMOC ON)
target_include_directories(rubia_editor_qt PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/../../generated")
target_link_libraries(rubia_editor_qt PUBLIC Qt6::Widgets Rubia::EditorCore)
target_compile_definitions(rubia_editor_qt PUBLIC QT_NO_KEYWORDS
    PRIVATE RUBIA_SOURCE_ASSETS="${PROJECT_SOURCE_DIR}/Assets")

if(RUBIA_BUILD_VULKAN)
    target_sources(rubia_editor_qt PRIVATE VulkanViewport.cpp VulkanViewport.hpp)
    target_link_libraries(rubia_editor_qt PRIVATE Rubia::RendererVulkan)
    target_compile_definitions(rubia_editor_qt PRIVATE RUBIA_QT_VULKAN)
    if(APPLE)
        enable_language(OBJCXX)
        target_sources(rubia_editor_qt PRIVATE MetalSurface.mm)
        set_target_properties(rubia_editor_qt PROPERTIES OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED YES)
        target_link_libraries(rubia_editor_qt PRIVATE "-framework AppKit" "-framework QuartzCore")
    endif()
endif()

add_executable(RubiaEditor WIN32 MACOSX_BUNDLE main.cpp)
set_target_properties(RubiaEditor PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.rubia.editor"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_NAME "RubiaEditor")
target_link_libraries(RubiaEditor PRIVATE Rubia::EditorQt)

# The macOS code signature treats everything in Contents/MacOS as executable
# code. Put data in Resources and finish deploying libraries before signing.
if(APPLE)
    set(editor_assets "$<TARGET_BUNDLE_CONTENT_DIR:RubiaEditor>/Resources/Assets")
else()
    set(editor_assets "$<TARGET_FILE_DIR:RubiaEditor>/Assets")
endif()
add_custom_command(TARGET RubiaEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/Assets/shaders"
        "${editor_assets}/shaders"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${editor_assets}/Scenes" "${editor_assets}/Models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/Assets/Scenes/MaterialStudy.rubia"
        "${editor_assets}/Scenes"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PROJECT_SOURCE_DIR}/Assets/Models/Suzanne.glb"
        "${editor_assets}/Models" VERBATIM)
if(APPLE AND TARGET Qt6::macdeployqt)
    # The toolchain deploys the linked compiler, but Slang also loads its
    # SPIR-V helper at runtime. It must be discoverable beside the compiler.
    get_filename_component(_slang_dir "${Slang_LIBRARY}" DIRECTORY)
    file(GLOB _slang_helpers "${_slang_dir}/libslang-glslang*.dylib"
                             "${_slang_dir}/libslang-glsl-module*.dylib")
    if(_slang_helpers)
        add_custom_command(TARGET RubiaEditor POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:RubiaEditor>/Frameworks"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_slang_helpers}
                "$<TARGET_BUNDLE_CONTENT_DIR:RubiaEditor>/Frameworks"
            VERBATIM)
    endif()
    # macdeployqt replaces the Qt SDK rpath with the bundle Frameworks path.
    # Do not leave development-only vcpkg paths in Finder-launched processes.
    if(DEFINED VCPKG_INSTALLED_DIR)
        get_filename_component(_qt_frameworks "${Qt6Core_DIR}/../.." ABSOLUTE)
        set_target_properties(RubiaEditor PROPERTIES BUILD_WITH_INSTALL_RPATH ON
            INSTALL_RPATH "${_qt_frameworks}")
    endif()
    set(_helpers "$<TARGET_BUNDLE_CONTENT_DIR:RubiaEditor>/Helpers")
    add_custom_command(TARGET RubiaEditor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_helpers}"
        COMMAND ${CMAKE_COMMAND} -E copy "${SlangCompiler_EXECUTABLE}" "${_helpers}/slangc"
        COMMAND install_name_tool -add_rpath "@executable_path/../Frameworks" "${_helpers}/slangc"
        COMMAND codesign --force --sign - "${_helpers}/slangc"
        COMMAND "$<TARGET_FILE:Qt6::macdeployqt>" "$<TARGET_BUNDLE_DIR:RubiaEditor>"
            -no-strip -always-overwrite
        COMMAND codesign --verify --deep "$<TARGET_BUNDLE_DIR:RubiaEditor>"
        VERBATIM)
endif()
if(WIN32)
    enable_language(RC)
    set(RUBIA_DESCRIPTION "Rubia Engine Editor")
    configure_file(../../RubiaEngine.rc.in generated/RubiaEngine.rc @ONLY)
    target_sources(RubiaEditor PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/RubiaEngine.rc")
    if(TARGET Qt6::windeployqt)
        set(deploy_tool "$<TARGET_FILE:Qt6::windeployqt>")
    else()
        set(deploy_tool "$<TARGET_FILE_DIR:Qt6::qmake>/windeployqt.exe")
    endif()
    add_custom_command(TARGET RubiaEditor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Slang::Compiler>"
            "$<TARGET_FILE:KTX::ktx>" "$<TARGET_FILE:zstd::libzstd_shared>"
            "$<TARGET_FILE_DIR:RubiaEditor>"
        COMMAND "${deploy_tool}" --no-translations "$<TARGET_FILE:RubiaEditor>"
        VERBATIM)
endif()

if(BUILD_TESTING AND RUBIA_BUILD_VULKAN AND RUBIA_ENABLE_GPU_TESTS)
    add_executable(qt_viewport_tests "${PROJECT_SOURCE_DIR}/tests/qt/ViewportTests.cpp")
    target_link_libraries(qt_viewport_tests PRIVATE Rubia::EditorQt)
    if(WIN32)
        add_dependencies(qt_viewport_tests RubiaEditor)
    endif()
    add_test(NAME qt-viewport-test COMMAND qt_viewport_tests)
    add_test(NAME qt-viewport-pixels-test COMMAND qt_viewport_tests --capture)
    set_tests_properties(qt-viewport-test qt-viewport-pixels-test PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE
        FAIL_REGULAR_EXPRESSION "validation layer [(]error[)]|Validation Error")
endif()
if(BUILD_TESTING)
    add_executable(qt_editor_tests "${PROJECT_SOURCE_DIR}/tests/qt/EditorTests.cpp")
    target_link_libraries(qt_editor_tests PRIVATE Rubia::EditorQt)
    if(WIN32)
        add_dependencies(qt_editor_tests RubiaEditor)
        if(TARGET Qt6::QOffscreenIntegrationPlugin)
            add_custom_command(TARGET qt_editor_tests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                    "$<TARGET_FILE_DIR:qt_editor_tests>/platforms" VERBATIM)
        endif()
    endif()
    add_test(NAME qt-editor-test COMMAND qt_editor_tests)
    set_tests_properties(qt-editor-test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
endif()
