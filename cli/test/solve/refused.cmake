include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")

run(2 solve)
expect_match("${err}" "solve takes FILE")

run(2 solve curve.bys maxiter)
expect_match("${err}" "expected name=value, got 'maxiter'")

run(2 solve curve.bys maxiter=x)
expect_match("${err}" "bad value in 'maxiter=x'")

run(2 solve curve.bys maxiter=5x)
expect_match("${err}" "bad value in 'maxiter=5x'")

run(2 solve curve.bys feastol_abs=1e-7x)
expect_match("${err}" "bad value in 'feastol_abs=1e-7x'")

run(2 solve curve.bys feastol_abs=+1e-7)
expect_match("${err}" "bad value in 'feastol_abs=\\+1e-7'")

run(2 solve curve.bys feastol_abs=0x1p-20)
expect_match("${err}" "bad value in 'feastol_abs=0x1p-20'")

run(2 solve curve.bys "feastol_abs= 1e-7")
expect_match("${err}" "bad value in 'feastol_abs= 1e-7'")

run(2 solve curve.bys presolve=maybe)
expect_match("${err}" "bad value in 'presolve=maybe'")

run(2 solve curve.bys stopping=nope)
expect_match("${err}" "bad value in 'stopping=nope'")

run(2 solve curve.bys nosuch=1)
expect_match("${err}" "unknown option in 'nosuch=1'")

run(1 solve curve.bys maxiter=-1)
expect_match("${err}" "error capi: .*maxiter")
if(NOT out STREQUAL "")
    message(FATAL_ERROR "a refused option printed a report\n${out}")
endif()

run(1 solve curve.bys threads=0)
expect_match("${err}" "option 'threads': 0 is outside")

run(1 solve curve.bys la_ldl=nosuch)
expect_match("${err}" "factor brick 'nosuch': is not registered")

file(WRITE "${WORK}/whole.mps" [=[NAME          whole
ROWS
 N  cost
 L  limit
COLUMNS
    MARKER                 'MARKER'                 'INTORG'
    x         cost         1.0   limit        1.0
    MARKER                 'MARKER'                 'INTEND'
RHS
    rhs       limit        4.0
ENDATA
]=])
run(1 solve whole.mps)
expect_match("${err}" "error capi: unsupported: .*integer variable")
