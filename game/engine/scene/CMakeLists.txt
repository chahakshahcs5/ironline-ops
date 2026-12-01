add_library(engine_scene STATIC
    src/MapConfig.cpp
    src/ArenaCatalog.cpp
)

target_include_directories(engine_scene
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_scene
    PUBLIC
        engine_core
        glm::glm
)

game_set_warnings(engine_scene)
