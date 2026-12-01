add_executable(fps_dedicated_server
    src/main.cpp
)

target_link_libraries(fps_dedicated_server
    PRIVATE
        engine_core
        engine_assets
        engine_scene
        engine_networking
        engine_physics
        gameplay_game_modes
        gameplay_weapons
        gameplay_ai
)

game_set_warnings(fps_dedicated_server)
