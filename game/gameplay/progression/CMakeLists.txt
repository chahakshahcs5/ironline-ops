add_library(gameplay_progression STATIC
    src/CareerCatalog.cpp
    src/ContractsCatalog.cpp
    src/LocalProfile.cpp
)

target_include_directories(gameplay_progression
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(gameplay_progression
    PUBLIC
        engine_core
        SDL3::SDL3
        glm::glm
        nlohmann_json::nlohmann_json
)

game_set_warnings(gameplay_progression)
