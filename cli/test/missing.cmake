include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)

run(1 convert absent.mps absent.bys)
expect_match("${err}" "error capi: file access: [^\n]*absent.mps")
string(REGEX MATCHALL "file access" found "${err}")
list(LENGTH found count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "the error is not printed once:\n${err}")
endif()
