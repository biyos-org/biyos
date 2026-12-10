include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)
include(${UTILS}/samples.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")
file(WRITE "${WORK}/small.mps" "${small_mps}")

run(0 solve curve.bys checking=full maxiter=5 feastol_abs=1e-7 stopping=gap presolve=false threads=2)
expect_match("${out}" "test feasibility [a-z]+ [^ ]+ 9\\.99999[0-9e-]*\n")
expect_match("${out}" "test gap ")
expect_match("${out}" "test iterations [a-z]+ [0-9]+ 5\n")

run(0 solve small.mps stopping=kkt)
expect_match("${out}" "test complementarity ")
if(out MATCHES "test gap ")
    message(FATAL_ERROR "stopping=kkt kept the gap test\n${out}")
endif()
