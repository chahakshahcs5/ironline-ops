add_library(gameplay_combat STATIC
    src/CombatSystem.cpp
)

target_include_directories(gameplay_combat
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(gameplay_combat
    PUBLIC
        engine_core
        glm::glm
)

game_set_warnings(gameplay_combat)
