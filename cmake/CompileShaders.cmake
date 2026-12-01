# Helper to compile bgfx .sc shaders offline via shaderc.

function(game_compile_shader)
    cmake_parse_arguments(ARG "" "SOURCE;TYPE;VARYING;OUT_NAME" "" ${ARGN})

    set(_profiles "")
    if(WIN32)
        list(APPEND _profiles "dx11:s_5_0:windows" "spirv:spirv:linux")
    elseif(ANDROID)
        list(APPEND _profiles "spirv:spirv:android" "essl:300_es:android")
    elseif(EMSCRIPTEN)
        list(APPEND _profiles "essl:300_es:asm.js")
    else()
        list(APPEND _profiles "spirv:spirv:linux" "glsl:150:linux")
    endif()

    set(_outputs "")
    foreach(_entry IN LISTS _profiles)
        string(REPLACE ":" ";" _parts "${_entry}")
        list(GET _parts 0 _folder)
        list(GET _parts 1 _profile)
        list(GET _parts 2 _platform)

        set(_out_dir "${CMAKE_SOURCE_DIR}/assets/shaders/compiled/${_folder}")
        set(_out_file "${_out_dir}/${ARG_OUT_NAME}.bin")

        add_custom_command(
            OUTPUT "${_out_file}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_out_dir}"
            COMMAND "${BGFX_SHADERC}"
                -f "${ARG_SOURCE}"
                -o "${_out_file}"
                --type "${ARG_TYPE}"
                --platform "${_platform}"
                -p "${_profile}"
                --varyingdef "${ARG_VARYING}"
                -i "${BGFX_SHADER_INCLUDE_DIR}"
                -O 3
            DEPENDS "${ARG_SOURCE}" "${ARG_VARYING}"
            COMMENT "Compiling bgfx ${ARG_TYPE} shader ${ARG_OUT_NAME} (${_folder})"
            VERBATIM
        )
        list(APPEND _outputs "${_out_file}")
    endforeach()

    set(GAME_COMPILED_SHADERS ${GAME_COMPILED_SHADERS} ${_outputs} PARENT_SCOPE)
endfunction()
