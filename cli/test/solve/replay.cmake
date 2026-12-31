include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")
file(WRITE "${WORK}/curve.repro" "REPRO 1
VERSION ${VERSION}
OPTIONS 3
threads environment 1
maxiter model 4
stopping model gap
${curve_bys}")

run(0 solve curve.bys maxiter=4 stopping=gap)
set(expected "${out}")
run(0 replay curve.repro)
if(NOT out STREQUAL expected)
    message(FATAL_ERROR "replay printed\n${out}instead of\n${expected}")
endif()

run(0 solve curve.bys stopping=gap threads=2)
set(expected "${out}")
run(0 replay curve.repro maxiter=3000 threads=2)
if(NOT out STREQUAL expected)
    message(FATAL_ERROR "replay with overrides printed\n${out}instead of\n${expected}")
endif()
expect_match("${out}" "^termination optimal\n")

run(2 replay)
expect_match("${err}" "replay takes REPRO")

run(2 replay curve.repro maxiter=x)
expect_match("${err}" "bad value in 'maxiter=x'")

run(2 --format bys replay curve.repro)
expect_match("${err}" "replay takes no --format")

run(1 replay curve.bys)
expect_match("${err}" "error ")
