add_library(gameplay_ai STATIC
    src/NavMesh.cpp
    src/BotBrain.cpp
)

target_include_directories(gameplay_ai
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(gameplay_ai
    PUBLIC
        engine_core
        engine_assets
        engine_scene
        engine_input
        engine_physics
        RecastNavigation::Recast
        RecastNavigation::Detour
        glm::glm
)

game_set_warnings(gameplay_ai)
