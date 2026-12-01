add_library(engine_renderer STATIC
    src/Camera.cpp
    src/GraphicsSettings.cpp
    src/ShaderManager.cpp
    src/Mesh.cpp
    src/ImGuiOverlay.cpp
    src/renderer/RendererLifecycle.cpp
    src/renderer/RendererScenePasses.cpp
    src/renderer/RendererPreviewAndPost.cpp
    src/vfx/VfxAtlasAndLifecycle.cpp
    src/vfx/VfxSpawners.cpp
    src/vfx/VfxUpdateAndRender.cpp
)

target_include_directories(engine_renderer
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(engine_renderer
    PUBLIC
        engine_core
        engine_input
        engine_assets
        SDL3::SDL3
        bgfx::bgfx
        bgfx::bx
        glm::glm
        imgui::imgui
)

if(ANDROID)
    target_link_libraries(engine_renderer PUBLIC EGL GLESv3 android log)
endif()

# Compile shaders as part of renderer build
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/lit/vs_lit.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/lit/varying.def.sc"
    OUT_NAME vs_lit
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/lit/fs_lit.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/lit/varying.def.sc"
    OUT_NAME fs_lit
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/shadow/vs_shadow.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/shadow/varying.def.sc"
    OUT_NAME vs_shadow
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/shadow/fs_shadow.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/shadow/varying.def.sc"
    OUT_NAME fs_shadow
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/sky/vs_sky.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/sky/varying.def.sc"
    OUT_NAME vs_sky
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/sky/fs_sky.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/sky/varying.def.sc"
    OUT_NAME fs_sky
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/vs_imgui.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/varying.def.sc"
    OUT_NAME vs_imgui
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/fs_imgui.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/varying.def.sc"
    OUT_NAME fs_imgui
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/vfx/vs_vfx.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/vfx/varying.def.sc"
    OUT_NAME vs_vfx
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/vfx/fs_vfx.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/vfx/varying.def.sc"
    OUT_NAME fs_vfx
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/post/vs_post.sc"
    TYPE vertex
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/post/varying.def.sc"
    OUT_NAME vs_post
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/post/fs_bloom.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/post/varying.def.sc"
    OUT_NAME fs_bloom
)
game_compile_shader(
    SOURCE "${CMAKE_SOURCE_DIR}/assets/shaders/post/fs_composite.sc"
    TYPE fragment
    VARYING "${CMAKE_SOURCE_DIR}/assets/shaders/post/varying.def.sc"
    OUT_NAME fs_composite
)

add_custom_target(compile_shaders DEPENDS ${GAME_COMPILED_SHADERS})
add_dependencies(engine_renderer compile_shaders)

game_set_warnings(engine_renderer)
