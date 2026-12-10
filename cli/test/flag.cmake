include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/utils/samples.cmake)

file(WRITE "${WORK}/small.mps" "${small_mps}")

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

run(2 fly small.mps)
expect_match("${err}" "unknown command 'fly'")

run(2 version 1)
expect_match("${err}" "version takes no operand")

run(2 convert small.mps)
expect_match("${err}" "convert takes IN and OUT")

run(2 check small.mps small.bys)
expect_match("${err}" "check takes FILE")

run(2 -o x.txt check small.mps)
expect_match("${err}" "check takes no -o")
if(EXISTS "${WORK}/x.txt")
    message(FATAL_ERROR "check with -o wrote x.txt")
endif()

run(2 -o x.txt convert small.mps small.bys)
expect_match("${err}" "convert takes no -o")
if(EXISTS "${WORK}/x.txt" OR EXISTS "${WORK}/small.bys")
    message(FATAL_ERROR "convert with -o wrote a file")
endif()

run(2 -o x.txt version)
expect_match("${err}" "version takes no -o")

run(2 --format mps version)
expect_match("${err}" "version takes no --format")
