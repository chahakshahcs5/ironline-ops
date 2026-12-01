set(APP_SOURCES
    src/main.cpp
    src/session/GameSessionBoot.cpp
    src/session/GameSessionInputAndMenus.cpp
    src/session/GameSessionSimulation.cpp
    src/session/GameSessionRenderAndHud.cpp
    src/assets/AssetLibrary.cpp
    src/audio/MatchAudioDispatcher.cpp
    src/network/BackendAuthAndProfile.cpp
    src/network/BackendMatchmakingAndLobby.cpp
    src/scene/ActorRenderer.cpp
    src/scene/WorldPropRenderer.cpp
    src/vfx/MatchVfxDispatcher.cpp
    src/ui/widgets/MapCard.cpp
    src/ui/widgets/PreviewViewport.cpp
    src/ui/widgets/UiTheme.cpp
    src/ui/widgets/WeaponCard.cpp
    src/ui/hud/GameHud.cpp
    src/ui/hud/HudComms.cpp
    src/ui/hud/HudFiringRange.cpp
    src/ui/hud/HudCrosshair.cpp
    src/ui/hud/HudKillFeedAndMarkers.cpp
    src/ui/hud/HudMinimap.cpp
    src/ui/hud/HudScopeOverlay.cpp
    src/ui/hud/HudTouchControls.cpp
    src/ui/menus/CareerMenu.cpp
    src/ui/menus/GameMenus.cpp
    src/ui/menus/MapEditorMenu.cpp
    src/ui/menus/MatchSetupMenu.cpp
    src/ui/menus/MatchSummaryMenu.cpp
    src/ui/menus/PauseMenu.cpp
    src/ui/menus/SettingsMenu.cpp
    src/ui/menus/StoreMenu.cpp
    src/ui/menus/TheaterMenu.cpp
    src/ui/menus/TitleMenu.cpp
)

if(ANDROID)
    add_library(main SHARED ${APP_SOURCES})
    set(APP_TARGET main)
else()
    if(WIN32)
        list(APPEND APP_SOURCES "${CMAKE_SOURCE_DIR}/game/platforms/windows/app.rc")
    endif()
    add_executable(fps_client ${APP_SOURCES})
    set(APP_TARGET fps_client)
    if(WIN32)
        set_target_properties(fps_client PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
endif()

target_include_directories(${APP_TARGET}
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${APP_TARGET}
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
)

if(EMSCRIPTEN)
    set_target_properties(${APP_TARGET} PROPERTIES SUFFIX ".html")
    target_link_options(${APP_TARGET} PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sMAX_WEBGL_VERSION=2"
        "--shell-file" "${CMAKE_SOURCE_DIR}/game/platforms/web/index.html"
        "--preload-file" "${CMAKE_SOURCE_DIR}/assets@/assets"
    )
    add_custom_command(TARGET ${APP_TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/game/platforms/web/net_transport.js"
            "${CMAKE_SOURCE_DIR}/game/platforms/web/favicon.ico"
            "${CMAKE_SOURCE_DIR}/game/platforms/web/icon-192.png"
            "${CMAKE_SOURCE_DIR}/game/platforms/web/icon-512.png"
            "${CMAKE_SOURCE_DIR}/game/platforms/web/manifest.webmanifest"
            "$<TARGET_FILE_DIR:${APP_TARGET}>"
    )
endif()

game_set_warnings(${APP_TARGET})
