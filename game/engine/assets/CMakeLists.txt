add_library(engine_assets STATIC
    src/GltfLoader.cpp
    src/ImageLoader.cpp
    src/SkeletalAnimator.cpp
)

target_include_directories(engine_assets
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${Stb_INCLUDE_DIR}"
)

target_link_libraries(engine_assets
    PUBLIC
        engine_core
        glm::glm
    PRIVATE
        cgltf::cgltf
)

game_set_warnings(engine_assets)
