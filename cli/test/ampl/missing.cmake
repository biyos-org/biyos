include(${UTILS}/run.cmake)

unset(ENV{biyos_options})
run(1 absent -AMPL)
expect_match("${err}" "error capi: file access: [^\n]*absent.nl")
if(EXISTS "${WORK}/absent.sol")
    message(FATAL_ERROR "a missing stub wrote absent.sol")
endif()
