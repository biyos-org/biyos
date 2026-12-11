cmake_minimum_required(VERSION 3.25)

project(biyos_cli LANGUAGES CXX)

option(BIYOS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

find_package(biyos 0.1.0 EXACT CONFIG REQUIRED)

if(MSVC)
    set(warnings /W4 /permissive-)
    set(errors /WX)
else()
    set(warnings
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion)
    set(errors -Werror)
endif()
if(BIYOS_WARNINGS_AS_ERRORS)
    list(APPEND warnings ${errors})
endif()

add_executable(biyos
    src/arguments.cpp
    src/commands/ampl.cpp
    src/commands/check.cpp
    src/commands/convert.cpp
    src/commands/replay.cpp
    src/commands/solve.cpp
    src/commands/version.cpp
    src/events.cpp
    src/formats.cpp
    src/main.cpp
    src/models.cpp
    src/options.cpp
    src/solving/interrupt.cpp
    src/solving/outcome.cpp
    src/solving/point.cpp
    src/solving/sol.cpp
    src/solving/solve.cpp
    src/solving/text.cpp)
target_include_directories(biyos PRIVATE src)
target_link_libraries(biyos PRIVATE biyos::biyos)
set_target_properties(biyos PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(biyos PRIVATE ${warnings})
if(MSVC)
    target_compile_definitions(biyos PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

enable_testing()

add_subdirectory(test)
