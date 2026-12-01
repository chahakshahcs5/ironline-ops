add_library(gameplay_weapons STATIC
    src/ThrowablesCatalog.cpp
    src/WeaponConfig.cpp
    src/WeaponInstance.cpp
    src/WeaponAttachments.cpp
)

target_include_directories(gameplay_weapons
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(gameplay_weapons
    PUBLIC
        engine_core
        glm::glm
)

game_set_warnings(gameplay_weapons)
