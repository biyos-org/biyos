include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/utils/samples.cmake)

file(WRITE "${WORK}/small.mps" "${small_mps}")
file(WRITE "${WORK}/small.txt" "${small_fixed}")
run(0 convert small.mps free.bys)
run(0 convert --format fixmps small.txt fixed.bys)
expect_same(free.bys fixed.bys)

file(WRITE "${WORK}/spaced.txt" "${spaced_fixed}")
run(0 convert --format fixmps spaced.txt spaced.bys)
run(1 convert --format mps spaced.txt wrong.bys)
expect_match("${err}" "bad file: file 'spaced.txt' line 5")
