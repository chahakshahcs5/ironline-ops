add_library(engine_networking STATIC
    src/ENetTransport.cpp
    src/http/HttpUrlAndHeaders.cpp
    src/http/HttpSyncWinHttp.cpp
    src/http/HttpSyncPosixAndWeb.cpp
    src/http/HttpClientAsync.cpp
    src/NetProtocol.cpp
    src/PredictionReconciler.cpp
    src/ServerDiscovery.cpp
    src/SnapshotInterpolator.cpp
    src/WebSocketRelay.cpp
)

target_include_directories(engine_networking
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(engine_networking
    PUBLIC
        engine_core
        engine_input
        glm::glm
)

if(EMSCRIPTEN)
    target_link_options(engine_networking PUBLIC "-sFETCH=1")
else()
    find_package(Threads REQUIRED)
    target_link_libraries(engine_networking PRIVATE unofficial::enet::enet Threads::Threads)
    if(WIN32)
        target_link_libraries(engine_networking PRIVATE ws2_32 winmm winhttp)
    else()
        find_package(CURL QUIET)
        if(CURL_FOUND)
            target_compile_definitions(engine_networking PRIVATE GAME_HAS_CURL=1)
            target_link_libraries(engine_networking PRIVATE CURL::libcurl)
        endif()
    endif()
endif()

game_set_warnings(engine_networking)
