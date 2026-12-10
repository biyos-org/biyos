include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/utils/samples.cmake)

file(WRITE "${WORK}/small.mps" "${small_mps}")
run(0 convert small.mps first.bys)
run(0 convert first.bys back.mps)
run(0 convert back.mps second.bys)
expect_same(first.bys second.bys)
