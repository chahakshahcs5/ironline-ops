add_library(engine_animation STATIC
    src/AnimationStateMachine.cpp
)

target_include_directories(engine_animation
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_animation
    PUBLIC
        engine_core
        glm::glm
)

if(TARGET ozz_animation)
    target_link_libraries(engine_animation PUBLIC ozz_animation)
    target_compile_definitions(engine_animation PUBLIC GAME_HAS_OZZ=1)
endif()

game_set_warnings(engine_animation)
