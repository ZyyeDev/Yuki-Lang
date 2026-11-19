cmake_minimum_required(VERSION 3.20)
project(YukiCompiler VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(yukic
    src/main.cpp
    src/lexer/lexer.cpp
    src/parser/parser.cpp
    src/backend/backend.cpp
    src/cli/cli.cpp
    src/net/net.c
)

if(MSVC)
    target_compile_options(yukic PRIVATE /W4 /permissive-)
else()
    target_compile_options(yukic PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MSVC)
    target_link_libraries(yukic PRIVATE ws2_32)
endif()
