include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

unset(ENV{biyos_options})
file(WRITE "${WORK}/bowl.nl" "${bowl_nl}")

run(0 bowl -AMPL)
file(STRINGS "${WORK}/bowl.sol" lines)
list(GET lines 0 message)
expect_match("${message}" "^biyos ${VERSION}: locally solved; claim local; objective 0\\.(5|49999)")
if(NOT out STREQUAL "${message}\n")
    message(FATAL_ERROR "standard output is not the message of bowl.sol\n${out}")
endif()
list(GET lines -1 objno)
expect_match("${objno}" "^objno 0 1$")

file(REMOVE "${WORK}/bowl.sol")
run(0 bowl.nl -AMPL)
if(NOT EXISTS "${WORK}/bowl.sol" OR EXISTS "${WORK}/bowl.nl.sol")
    message(FATAL_ERROR "a stub given with .nl did not write bowl.sol")
endif()

run(0 bowl -AMPL "la_ldl=\"lapack\"")

file(MAKE_DIRECTORY "${WORK}/a b")
set(ENV{biyos_options} "repro=\"${WORK}/a b/r.bys\" maxiter=50")
run(0 bowl -AMPL)
unset(ENV{biyos_options})
