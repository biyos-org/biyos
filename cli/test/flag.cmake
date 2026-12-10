include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)

run(2 --loud version)
expect_match("${err}" "unknown flag --loud\nusage: biyos")

run(2)
expect_match("${err}" "no command")

run(2 solve small.mps)
expect_match("${err}" "unknown command 'solve'")

run(2 version 1)
expect_match("${err}" "version takes no operand")
