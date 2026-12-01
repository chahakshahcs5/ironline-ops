add_library(engine_ecs STATIC
    src/World.cpp
)

target_include_directories(engine_ecs
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_ecs
    PUBLIC
        EnTT::EnTT
        glm::glm
)

game_set_warnings(engine_ecs)
