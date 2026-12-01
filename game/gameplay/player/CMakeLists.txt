add_library(gameplay_player STATIC
    src/CharacterConfig.cpp
    src/CharacterController.cpp
    src/viewmodel/ViewmodelAssets.cpp
    src/viewmodel/ViewmodelAnimation.cpp
    src/viewmodel/ViewmodelRender.cpp
    src/OperatorCatalog.cpp
    src/PlayerCameraRig.cpp
)

target_include_directories(gameplay_player
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(gameplay_player
    PUBLIC
        engine_core
        engine_input
        engine_physics
        engine_renderer
        gameplay_weapons
        glm::glm
)

game_set_warnings(gameplay_player)
