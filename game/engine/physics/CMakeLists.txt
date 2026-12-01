add_library(engine_physics STATIC
    src/PhysicsWorld.cpp
    src/CharacterBody.cpp
    src/RagdollSystem.cpp
)

target_include_directories(engine_physics
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(engine_physics
    PUBLIC
        engine_core
        engine_assets
        Jolt::Jolt
        glm::glm
)

game_set_warnings(engine_physics)
