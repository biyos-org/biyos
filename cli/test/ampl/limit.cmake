include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/bowl.nl" "${bowl_nl}")

set(ENV{biyos_options} "  maxiter=1\tcompltol_abs=0 ")
run(0 bowl -AMPL)
expect_match("${out}" "^biyos ${VERSION}: iteration limit; claim none[^\n]*\n$")
expect_match("${err}" "warning ipm: [^\n]*compltol_abs at zero")
file(STRINGS "${WORK}/bowl.sol" lines)
list(GET lines -1 objno)
expect_match("${objno}" "^objno 0 400$")

unset(ENV{biyos_options})
run(0 bowl -AMPL maxiter=1)
file(STRINGS "${WORK}/bowl.sol" lines)
list(GET lines -1 objno)
expect_match("${objno}" "^objno 0 400$")

set(ENV{biyos_options} "maxiter=1")
run(0 bowl -AMPL maxiter=3000)
file(STRINGS "${WORK}/bowl.sol" lines)
list(GET lines -1 objno)
expect_match("${objno}" "^objno 0 1$")
