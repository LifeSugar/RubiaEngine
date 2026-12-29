# Shared by Qt, the runtime and headless tests. No UI, window or GPU backend.
add_library(rubia_editor_core STATIC
    EditorContext.hpp
    OrbitCamera.cpp
    OrbitCamera.hpp
    EditorSelection.cpp
    EditorSelection.hpp
    content/EditorAssetController.cpp
    content/EditorAssetController.hpp
    content/EditorImports.hpp
    content/MaterialTools.hpp
    content/MaterialTools.cpp
    content/TextureReimportQueue.cpp
    content/TextureReimportQueue.hpp
    content/DemoContent.cpp
    content/DemoContent.hpp
)
add_library(Rubia::EditorCore ALIAS rubia_editor_core)
target_include_directories(rubia_editor_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(rubia_editor_core PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(rubia_editor_core PUBLIC Rubia::Engine Rubia::Importers rubia_project_options)

if(RUBIA_BUILD_QT_EDITOR)
    add_subdirectory(qt)
endif()
