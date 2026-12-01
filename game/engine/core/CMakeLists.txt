add_library(engine_core STATIC
    src/Log.cpp
    src/FrameTimer.cpp
    src/Vfs.cpp
    src/Config.cpp
    src/Localization.cpp
    src/Telemetry.cpp
)

target_include_directories(engine_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_core
    PUBLIC
        SDL3::SDL3
        spdlog::spdlog
        nlohmann_json::nlohmann_json
)

game_set_warnings(engine_core)
