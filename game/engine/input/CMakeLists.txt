add_library(engine_input STATIC
    src/GamepadInput.cpp
    src/InputState.cpp
    src/InputActions.cpp
    src/MobileInput.cpp
)

target_include_directories(engine_input
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_input
    PUBLIC
        SDL3::SDL3
)

game_set_warnings(engine_input)
