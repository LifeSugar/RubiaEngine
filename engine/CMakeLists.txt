add_library(rubia_engine STATIC)
add_library(Rubia::Engine ALIAS rubia_engine)

target_include_directories(rubia_engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(rubia_engine
    PUBLIC
        Rubia::ShaderTypes
        rubia_project_options
)

add_subdirectory(asset)
add_subdirectory(math)
add_subdirectory(render)
add_subdirectory(scene)
