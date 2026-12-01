add_executable(engine_unit_tests
    unit/test_core_assets.cpp
    unit/test_gameplay_m2.cpp
    unit/test_offline_m3.cpp
    unit/test_networking_m4.cpp
    unit/test_polish_m5.cpp
    unit/test_phase6.cpp
    unit/test_phase7.cpp
    unit/test_phase8.cpp
    unit/test_phase9_gameplay.cpp
    unit/test_phase10_gameplay.cpp
)

target_link_libraries(engine_unit_tests
    PRIVATE
        engine_core
        engine_input
        engine_assets
        engine_scene
        engine_renderer
        engine_audio
        engine_ecs
        engine_physics
        engine_animation
        engine_networking
        gameplay_player
        gameplay_weapons
        gameplay_combat
        gameplay_ai
        gameplay_game_modes
        gameplay_progression
        Catch2::Catch2WithMain
)

if(WIN32)
    target_link_libraries(engine_unit_tests PRIVATE ws2_32)
endif()

game_set_warnings(engine_unit_tests)

include(Catch)
catch_discover_tests(engine_unit_tests)
