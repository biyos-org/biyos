cmake_minimum_required(VERSION 3.25)

project(biyos_bench LANGUAGES CXX)

enable_testing()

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

add_library(tool STATIC tool.cpp)
target_link_libraries(tool PUBLIC biyos::biyos)
set_target_properties(tool PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(tool PRIVATE ${warnings})

add_executable(roundtrip roundtrip.cpp)
target_link_libraries(roundtrip PRIVATE tool)
set_target_properties(roundtrip PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(roundtrip PRIVATE ${warnings})

add_executable(derivs derivs.cpp)
target_link_libraries(derivs PRIVATE tool)
set_target_properties(derivs PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(derivs PRIVATE ${warnings})

add_executable(solve solve.cpp)
target_link_libraries(solve PRIVATE tool)
set_target_properties(solve PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(solve PRIVATE ${warnings})

set(scratch ${CMAKE_CURRENT_BINARY_DIR}/scratch)
file(MAKE_DIRECTORY ${scratch})
set(tiny ${CMAKE_CURRENT_BINARY_DIR}/tiny.mps)
set(spaced ${CMAKE_CURRENT_BINARY_DIR}/spaced.mps)
file(WRITE ${tiny} [=[
NAME TINY
ROWS
 N COST
 L LIM
COLUMNS
 X COST 1 LIM 1
 Y COST 2 LIM 1
RHS
 RHS LIM 4
BOUNDS
 UP BND X 3
ENDATA
]=])
file(WRITE ${spaced} [=[
NAME          SPACED
ROWS
 N  COST
COLUMNS
    Y" \2     COST                 1
ENDATA
]=])

function(biyos_add_tool_test name)
    add_test(NAME ${name} COMMAND ${ARGN})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT_MODIFICATION PATH=path_list_prepend:$<TARGET_FILE_DIR:biyos::biyos>)
endfunction()

biyos_add_tool_test(roundtrip.same roundtrip --scratch ${scratch} ${tiny})
biyos_add_tool_test(roundtrip.unwritable roundtrip --scratch ${scratch} ${spaced} fixed)
biyos_add_tool_test(roundtrip.usage roundtrip ${tiny})
biyos_add_tool_test(derivs.agree derivs ${tiny})
biyos_add_tool_test(derivs.scratch derivs --scratch ${scratch} ${tiny})
set_tests_properties(roundtrip.same PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "same", "times": {"read": [^}]*, "reread": [^}]*}, "figures": {}, "detail": ""}
$]=])
set_tests_properties(roundtrip.unwritable PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "unwritable", .*"detail": "[^"]*name 'Y\\" \\\\2' cannot be written[^"]*"}
$]=])
set_tests_properties(roundtrip.usage PROPERTIES
    PASS_REGULAR_EXPRESSION "usage: roundtrip --scratch <folder> <file>")
set_tests_properties(derivs.agree derivs.scratch PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "agree", "times": {"read": [^}]*, "eval": [^}]*}, "figures": {}, "detail": ""}
$]=])
biyos_add_tool_test(solve.solved solve --scratch ${scratch} ${tiny} --optimum 0)
biyos_add_tool_test(solve.mismatch solve --scratch ${scratch} ${tiny} --optimum 1)
biyos_add_tool_test(solve.missing solve --scratch ${scratch} ${CMAKE_CURRENT_BINARY_DIR}/missing.mps)
set_tests_properties(solve.solved PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "local", "times": {"read": [^}]*, "solve": [^}]*}, "figures": {"claim": "local", "objective": [^,]*, "feasibility": [^,]*, "stationarity": [^,]*, "complementarity": [^,]*, .*"iterations": [0-9]+, "distance": [^}]*}, "detail": ""}
$]=])
set_tests_properties(solve.mismatch PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "mismatch", .*"distance": 0\.9[0-9]*}, "detail": "objective [^"]* against optimum 1"}
$]=])
set_tests_properties(solve.missing PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", "times": {}, "figures": {}, "detail": "[^"]*missing\.mps[^"]*cannot be opened"}
$]=])
