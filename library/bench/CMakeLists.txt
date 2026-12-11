add_executable(linalg
    front.cpp
    main.cpp
    market.cpp
    phases.cpp
    systems.cpp
    utils/entries.cpp
    utils/record.cpp
    utils/spec.cpp
    utils/timing.cpp)
target_include_directories(linalg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(linalg PRIVATE biyos_internal)
set_target_properties(linalg PROPERTIES CXX_EXTENSIONS OFF)
biyos_set_warnings(linalg)

function(biyos_add_bench name)
    add_test(NAME bench.${name} COMMAND linalg ${ARGN})
endfunction()

biyos_add_bench(lapack la_ldl=lapack grid:6:10)
biyos_add_bench(native la_ldl=multifrontal grid:6:10)
biyos_add_bench(blas la_ldl=multifrontal la_kernel=blas cube:4:20)
biyos_add_bench(threads la_ldl=multifrontal threads=2 cube:4:20)
biyos_add_bench(front front:40:20)
biyos_add_bench(spec grid:x:2)
biyos_add_bench(crowded grid:2:3)
biyos_add_bench(missing missing.mtx)
biyos_add_bench(scratch la_ldl=lapack --scratch ${CMAKE_CURRENT_BINARY_DIR} grid:6:10)
biyos_add_bench(nofolder la_ldl=lapack --scratch grid:6:10)
set_tests_properties(bench.spec bench.crowded bench.missing bench.nofolder PROPERTIES WILL_FAIL TRUE)
set_tests_properties(bench.lapack bench.native PROPERTIES FAIL_REGULAR_EXPRESSION "refactor 0\n")

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/small.mtx
    "%%MatrixMarket matrix coordinate real symmetric\n"
    "% comment\n"
    "3 3 4\n"
    "1 1 1\n"
    "2 1 1.5\n"
    "2 2 4\n"
    "3 3 -1.5e0\n")
biyos_add_bench(market ${CMAKE_CURRENT_BINARY_DIR}/small.mtx)
set_tests_properties(bench.market PROPERTIES
    PASS_REGULAR_EXPRESSION "nonzeros 4\n.*positive 2\nnegative 1\nzero 0\n")
biyos_add_bench(record ${CMAKE_CURRENT_BINARY_DIR}/small.mtx)
set_tests_properties(bench.record PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "solved", "times": {"analyse": [^}]*, "solve": [^}]*}, "figures": {"size": 3, "nonzeros": 4, [^}]*"claim": "exact", "backward": [^}]*}, "detail": ""}
$]=])

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/upper.mtx
    "%%MatrixMarket matrix coordinate real symmetric\n"
    "2 2 2\n"
    "1 1 1\n"
    "1 2 1\n")
biyos_add_bench(upper ${CMAKE_CURRENT_BINARY_DIR}/upper.mtx)
set_tests_properties(bench.upper PROPERTIES
    PASS_REGULAR_EXPRESSION "line 4: has an entry above the diagonal")

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/repeat.mtx
    "%%MatrixMarket matrix coordinate real symmetric\n"
    "2 2 3\n"
    "2 1 1\n"
    "1 1 1\n"
    "2 1 1\n")
biyos_add_bench(repeat ${CMAKE_CURRENT_BINARY_DIR}/repeat.mtx)
set_tests_properties(bench.repeat PROPERTIES
    PASS_REGULAR_EXPRESSION "line 5: repeats the entry of line 3")

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/singular.mtx
    "%%MatrixMarket matrix coordinate real symmetric\n"
    "2 2 3\n"
    "1 1 1\n"
    "2 1 1\n"
    "2 2 1\n")
biyos_add_bench(singular ${CMAKE_CURRENT_BINARY_DIR}/singular.mtx)
set_tests_properties(bench.singular PROPERTIES
    PASS_REGULAR_EXPRESSION "positive 1\nnegative 0\nzero 1\n.*singular with 1 zero pivots\n")
biyos_add_bench(detail ${CMAKE_CURRENT_BINARY_DIR}/singular.mtx)
set_tests_properties(bench.detail PROPERTIES
    PASS_REGULAR_EXPRESSION [=[
{"outcome": "singular", .*"zero": 1, .*"detail": "singular with 1 zero pivots"}
$]=])
