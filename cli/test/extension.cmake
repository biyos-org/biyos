include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/utils/samples.cmake)

file(WRITE "${WORK}/small.txt" "${small_mps}")
run(2 convert small.txt small.bys)
expect_match("${err}" "no format for 'small.txt'")
expect_match("${err}" "usage: biyos")

file(WRITE "${WORK}/small.mps" "${small_mps}")
run(2 convert small.mps small.out)
expect_match("${err}" "no format for 'small.out'")
if(EXISTS "${WORK}/small.out")
    message(FATAL_ERROR "a usage error wrote small.out")
endif()

file(WRITE "${WORK}/MODEL.MPS" "${small_mps}")
run(0 convert MODEL.MPS upper.BYS)
run(0 convert small.mps lower.bys)
expect_same(upper.BYS lower.bys)
