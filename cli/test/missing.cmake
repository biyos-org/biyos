include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)

run(1 convert absent.mps absent.bys)
expect_match("${err}" "biyos: file access: [^\n]*absent.mps")
