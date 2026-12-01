add_library(engine_audio STATIC
    src/AudioEngine.cpp
    src/VoiceCodec.cpp
)

target_include_directories(engine_audio
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${MINIAUDIO_INCLUDE_DIR}"
)

target_link_libraries(engine_audio
    PUBLIC
        engine_core
        glm::glm
)

game_set_warnings(engine_audio)
