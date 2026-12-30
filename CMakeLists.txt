cmake_minimum_required(VERSION 3.20)
project(YukiCompiler VERSION 0.1.0 LANGUAGES C CXX)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/base")
set(BASE_EMBED_H "${CMAKE_CURRENT_BINARY_DIR}/base_embed.h")

add_custom_command(
    OUTPUT "${BASE_EMBED_H}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_base.py" "${BASE_DIR}/config.toml" "${BASE_DIR}/main.yuki"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_base.py"
        "${BASE_DIR}" "${BASE_EMBED_H}"
    COMMENT "Generating embedded base template header"
    VERBATIM
)

add_executable(yukic
    src/main.cpp
    src/lexer/lexer.cpp
    src/parser/parser.cpp
    src/backend/backend.cpp
    src/cli/cli.cpp
)

add_library(yuki_runtime STATIC src/net/net.c)
set_target_properties(yuki_runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(yukic PRIVATE "${BASE_EMBED_H}")
target_include_directories(yukic PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

if(MSVC)
    target_compile_options(yukic PRIVATE /W4 /permissive-)
else()
    target_compile_options(yukic PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(yuki_runtime PUBLIC ws2_32)
elseif(UNIX)
    target_link_libraries(yuki_runtime PUBLIC m)
endif()

include(cmake/Yuki.cmake)
