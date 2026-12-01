add_library(gameplay_game_modes STATIC
    src/GameModeConfig.cpp
    src/MutatorsCatalog.cpp
    src/PickupCatalog.cpp
    src/TheaterReplay.cpp
    src/local_match/MatchSessionLifecycle.cpp
    src/local_match/MatchEconomyAndLoadout.cpp
    src/local_match/MatchWorldPropsAndPickups.cpp
    src/local_match/MatchGadgets.cpp
    src/local_match/MatchFiringRange.cpp
    src/local_match/MatchCombatAndAbilities.cpp
    src/local_match/MatchBallisticsAndProjectiles.cpp
    src/local_match/MatchModeObjectives.cpp
    src/local_match/MatchSimulationStep.cpp
    src/local_match/MatchSnapshotAndReplay.cpp
    src/server_match/ServerSessionInitAndActors.cpp
    src/server_match/ServerNetworkAndAudit.cpp
    src/server_match/ServerTickAndCombat.cpp
    src/RemoteClientAuthority.cpp
)

target_include_directories(gameplay_game_modes
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(gameplay_game_modes
    PUBLIC
        engine_core
        engine_audio
        engine_assets
        engine_scene
        engine_ecs
        engine_input
        engine_networking
        engine_physics
        engine_animation
        gameplay_player
        gameplay_weapons
        gameplay_combat
        gameplay_ai
        glm::glm
)

game_set_warnings(gameplay_game_modes)
