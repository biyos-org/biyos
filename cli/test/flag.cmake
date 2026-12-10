include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)

run(2 --loud version)
expect_match("${err}" "unknown flag --loud\nusage: biyos")

run(2 --level loud version)
expect_match("${err}" "unknown level 'loud'")

run(2 version --level)
expect_match("${err}" "--level needs a value")

run(2 version --format)
expect_match("${err}" "--format needs a value")

run(2 convert --format xyz small.mps small.bys)
expect_match("${err}" "unknown format 'xyz'")

run(2)
expect_match("${err}" "no command")

run(2 solve small.mps)
expect_match("${err}" "unknown command 'solve'")

run(2 version 1)
expect_match("${err}" "version takes no operand")

run(2 convert small.mps)
expect_match("${err}" "convert takes IN and OUT")

run(2 check small.mps small.bys)
expect_match("${err}" "check takes FILE")
