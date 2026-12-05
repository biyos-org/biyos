add_executable(linalg
    front.cpp
    main.cpp
    phases.cpp
    systems.cpp
    utils/entries.cpp
    utils/spec.cpp
    utils/timing.cpp)
target_include_directories(linalg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(linalg PRIVATE biyos_internal)
set_target_properties(linalg PROPERTIES CXX_EXTENSIONS OFF)
biyos_set_warnings(linalg)

function(biyos_add_bench name)
    add_test(NAME bench.${name} COMMAND linalg ${ARGN})
endfunction()

biyos_add_bench(lapack grid:6:10)
biyos_add_bench(native la_ldl=multifrontal grid:6:10)
biyos_add_bench(blas la_ldl=multifrontal la_kernel=blas cube:4:20)
biyos_add_bench(threads la_ldl=multifrontal threads=2 cube:4:20)
biyos_add_bench(front front:40:20)
biyos_add_bench(spec grid:x:2)
biyos_add_bench(crowded grid:2:3)
set_tests_properties(bench.spec bench.crowded PROPERTIES WILL_FAIL TRUE)

