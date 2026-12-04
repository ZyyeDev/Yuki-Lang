include_guard(GLOBAL)

function(yuki_add_sources target)
    if(NOT TARGET "${target}")
        message(FATAL_ERROR "yuki_add_sources: '${target}' is not a CMake target")
    endif()
    if(NOT TARGET yukic)
        message(FATAL_ERROR "yuki_add_sources requires the yukic target; add Yuki with add_subdirectory() first")
    endif()
    if(NOT TARGET yuki_runtime)
        message(FATAL_ERROR "yuki_add_sources requires the yuki_runtime target")
    endif()
    if(NOT ARGN)
        message(FATAL_ERROR "yuki_add_sources needs at least one .yuki file")
    endif()

    foreach(yuki_source IN LISTS ARGN)
        get_filename_component(yuki_source_abs "${yuki_source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        if(NOT EXISTS "${yuki_source_abs}")
            message(FATAL_ERROR "Yuki source not found: ${yuki_source_abs}")
        endif()

        get_filename_component(yuki_extension "${yuki_source_abs}" EXT)
        if(NOT yuki_extension STREQUAL ".yuki")
            message(FATAL_ERROR "Expected a .yuki source file: ${yuki_source}")
        endif()

        get_filename_component(yuki_stem "${yuki_source_abs}" NAME_WE)
        string(MD5 yuki_hash "${yuki_source_abs}")
        if(MSVC)
            set(yuki_object_ext ".obj")
        else()
            set(yuki_object_ext ".o")
        endif()
        set(yuki_object "${CMAKE_CURRENT_BINARY_DIR}/yuki/${target}/${yuki_stem}_${yuki_hash}${yuki_object_ext}")

        add_custom_command(
            OUTPUT "${yuki_object}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/yuki/${target}"
            COMMAND "$<TARGET_FILE:yukic>" --emit-obj "${yuki_source_abs}" -o "${yuki_object}"
            DEPENDS "${yuki_source_abs}" yukic
            COMMENT "Compiling ${yuki_source} with Yuki"
            VERBATIM
        )
        set_source_files_properties("${yuki_object}" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)
        target_sources("${target}" PRIVATE "${yuki_object}")
    endforeach()

    target_link_libraries("${target}" PRIVATE yuki_runtime)
endfunction()
