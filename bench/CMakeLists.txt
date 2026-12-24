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

add_executable(linalg
    linalg.cpp
    linalg/backward.cpp
    linalg/factor.cpp
    linalg/market.cpp
    linalg/matrix.cpp
    linalg/options.cpp
    linalg/record.cpp
    linalg/spec.cpp
    linalg/systems.cpp)
target_include_directories(linalg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(linalg PRIVATE tool)
set_target_properties(linalg PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(linalg PRIVATE ${warnings})

set(scratch ${CMAKE_CURRENT_BINARY_DIR}/scratch)
file(MAKE_DIRECTORY ${scratch})
set(tiny ${CMAKE_CURRENT_BINARY_DIR}/tiny.mps)
set(spaced ${CMAKE_CURRENT_BINARY_DIR}/spaced.mps)
set(knapsack ${CMAKE_CURRENT_BINARY_DIR}/knapsack.mps)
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
file(WRITE ${knapsack} [=[
NAME KNAPSACK
ROWS
 N COST
 L ROOM
COLUMNS
 X COST -8 ROOM 5
 Y COST -11 ROOM 7
 Z COST -6 ROOM 4
 W COST -4 ROOM 3
RHS
 RHS ROOM 14
BOUNDS
 BV BND X
 BV BND Y
 BV BND Z
 BV BND W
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
biyos_add_tool_test(solve.tree solve --scratch ${scratch} ${knapsack} --optimum -21.001)
biyos_add_tool_test(solve.wrong solve --scratch ${scratch} ${knapsack} --optimum -21.01)
set_tests_properties(solve.solved PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "optimal", "times": {"read": [^}]*, "solve": [^}]*}, "figures": {"claim": "global", "objective": [^,]*, "feasibility": [^,]*, "stationarity": [^,]*, "complementarity": [^,]*, .*"iterations": [0-9]+, "distance": [^}]*}, "detail": ""}
$]=])
set_tests_properties(solve.mismatch PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "mismatch", .*"distance": 0\.9[0-9]*}, "detail": "objective [^"]* against optimum 1"}
$]=])
set_tests_properties(solve.tree PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "optimal", .*"claim": "global", "objective": -2[01]\.?[0-9]*, .*"nodes": [0-9]+, "bound": -21\.?[0-9]*, "distance": [^}]*}, "detail": ""}
$]=])
set_tests_properties(solve.wrong PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "mismatch", .*"bound": -21\.?[0-9]*, "distance": 0\.0[0-9]*}, "detail": "objective [^"]* against optimum -21\.01[^"]*"}
$]=])
set_tests_properties(solve.missing PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", "times": {}, "figures": {}, "detail": "[^"]*missing\.mps[^"]*cannot be opened"}
$]=])

set(small ${CMAKE_CURRENT_BINARY_DIR}/small.mtx)
set(upper ${CMAKE_CURRENT_BINARY_DIR}/upper.mtx)
set(repeat ${CMAKE_CURRENT_BINARY_DIR}/repeat.mtx)
set(singular ${CMAKE_CURRENT_BINARY_DIR}/singular.mtx)
set(plus ${CMAKE_CURRENT_BINARY_DIR}/plus.mtx)
set(signs ${CMAKE_CURRENT_BINARY_DIR}/signs.mtx)
set(growth ${CMAKE_CURRENT_BINARY_DIR}/growth.mtx)
file(WRITE ${small} [=[
%%MatrixMarket matrix coordinate real symmetric
% comment
3 3 4
1 1 1
2 1 1.5
2 2 4
3 3 -1.5e0
]=])
file(WRITE ${upper} [=[
%%MatrixMarket matrix coordinate real symmetric
2 2 2
1 1 1
1 2 1
]=])
file(WRITE ${repeat} [=[
%%MatrixMarket matrix coordinate real symmetric
2 2 3
2 1 1
1 1 1
2 1 1
]=])
file(WRITE ${singular} [=[
%%MatrixMarket matrix coordinate real symmetric
2 2 3
1 1 1
2 1 1
2 2 1
]=])
file(WRITE ${plus} [=[
%%MatrixMarket matrix coordinate real symmetric
2 2 2
1 1 +1.5
2 2 -1
]=])
file(WRITE ${signs} [=[
%%MatrixMarket matrix coordinate real symmetric
2 2 2
1 1 +-1.5
2 2 -1
]=])
file(WRITE ${growth} [=[
%%MatrixMarket matrix coordinate real symmetric
3 3 5
1 1 1e-20
2 1 1
2 2 1
3 2 1
3 3 1
]=])
set(unguarded la_pivtol=1e-300 la_pivzero=0 la_scale=none la_refine=none la_order=natural)

biyos_add_tool_test(linalg.lapack linalg la_ldl=lapack grid:6:10)
biyos_add_tool_test(linalg.native linalg la_ldl=multifrontal grid:6:10)
biyos_add_tool_test(linalg.blas linalg la_ldl=multifrontal la_kernel=blas cube:4:20)
biyos_add_tool_test(linalg.threads linalg la_ldl=multifrontal threads=2 cube:4:20)
biyos_add_tool_test(linalg.scratch linalg la_ldl=lapack --scratch ${scratch} grid:6:10)
biyos_add_tool_test(linalg.backward linalg grid:6:10)
biyos_add_tool_test(linalg.market linalg ${small})
biyos_add_tool_test(linalg.singular linalg ${singular})
biyos_add_tool_test(linalg.plus linalg ${plus})
biyos_add_tool_test(linalg.inaccurate linalg ${unguarded} ${growth})
biyos_add_tool_test(linalg.mismatch linalg la_pivzero=1 grid:6:10)
biyos_add_tool_test(linalg.signs linalg ${signs})
biyos_add_tool_test(linalg.saddle linalg la_order=matched grid:20:100)
biyos_add_tool_test(linalg.upper linalg ${upper})
biyos_add_tool_test(linalg.repeat linalg ${repeat})
biyos_add_tool_test(linalg.missing linalg ${CMAKE_CURRENT_BINARY_DIR}/missing.mtx)
biyos_add_tool_test(linalg.spec linalg grid:x:2)
biyos_add_tool_test(linalg.crowded linalg grid:2:3)
biyos_add_tool_test(linalg.option linalg la_nothing=1 grid:6:10)
biyos_add_tool_test(linalg.nofolder linalg la_ldl=lapack --scratch grid:6:10)
biyos_add_tool_test(linalg.usage linalg)
set_tests_properties(linalg.lapack linalg.native linalg.blas linalg.threads linalg.scratch PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", "times": {"analyse": [^,]*, "factor": [^,]*, "refactor": [^,]*, "solve": [^}]*}, "figures": {"size": [0-9]+, "nonzeros": [0-9]+, "positive": [0-9]+, "negative": [0-9]+, "zero": 0, "delayed": [0-9]+, "perturbed": 0, "claim": "exact", "backward": [^}]*}, "detail": ""}
$]=]
    FAIL_REGULAR_EXPRESSION "factor (0|[0-9.]+e-(0[7-9]|[1-9][0-9]))\n")
set_tests_properties(linalg.native PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", "times": {"analyse": [^,]*, "factor": [^,]*, "refactor": [^,]*, "solve": [^}]*}, "figures": {"size": 46, "nonzeros": 136, "positive": 36, "negative": 10, "zero": 0, "delayed": [0-9]+, "perturbed": 0, "claim": "exact", "backward": [^}]*}, "detail": ""}
$]=])
set_tests_properties(linalg.backward PROPERTIES
    PASS_REGULAR_EXPRESSION [=["backward": ([1-9](\.[0-9]+)?e-(1[1-9]|[2-9][0-9]|[1-9][0-9][0-9])|1e-10)}, "detail": ""}
$]=])
set_tests_properties(linalg.market PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", .*"figures": {"size": 3, "nonzeros": 4, "positive": 2, "negative": 1, "zero": 0, "delayed": 0, "perturbed": 0, "claim": "exact", "backward": [^}]*}, "detail": ""}
$]=])
set_tests_properties(linalg.singular PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "singular", "times": {"analyse": [^,]*, "factor": [^,]*, "refactor": [^}]*}, .*"positive": 1, "negative": 0, "zero": 1, .*"detail": "singular with 1 zero pivots"}
$]=])
set_tests_properties(linalg.inaccurate PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "inaccurate", .*"zero": 0, .*"detail": "backward [^"]* above 1e-08"}
$]=])
set_tests_properties(linalg.mismatch PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "mismatch", .*"detail": "inertia 0 0 46 against 36 10 0"}
$]=])
set_tests_properties(linalg.plus PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", .*"positive": 1, "negative": 1, "zero": 0, .*"detail": ""}
$]=])
set_tests_properties(linalg.signs PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", .*"detail": "[^"]*signs\.mtx' line 3: has value '\+-1\.5', not a finite number"}
$]=])
set_tests_properties(linalg.saddle PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", .*"positive": 400, "negative": 100, "zero": 0, "delayed": 0, .*"detail": ""}
$]=])
set_tests_properties(linalg.upper PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", .*"detail": "[^"]*upper\.mtx' line 4: has an entry above the diagonal[^"]*"}
$]=])
set_tests_properties(linalg.repeat PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", .*"detail": "[^"]*repeat\.mtx' line 5: repeats the entry of line 3"}
$]=])
set_tests_properties(linalg.missing PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "error", .*"detail": "[^"]*missing\.mtx': cannot be opened"}
$]=])
set_tests_properties(linalg.spec PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
"detail": "spec 'grid:x:2': needs a positive size and a count, as grid:30:100"}
$]=])
set_tests_properties(linalg.crowded PROPERTIES
    PASS_REGULAR_EXPRESSION [=["detail": "spec: needs at most 2 constraints"}
$]=])
set_tests_properties(linalg.option PROPERTIES
    PASS_REGULAR_EXPRESSION [=[{"outcome": "error", .*"detail": "[^"]*la_nothing[^"]*"}
$]=])
set_tests_properties(linalg.nofolder PROPERTIES
    PASS_REGULAR_EXPRESSION [=["detail": "--scratch: needs a folder"}
$]=])
set_tests_properties(linalg.usage PROPERTIES
    PASS_REGULAR_EXPRESSION "usage: linalg ")
