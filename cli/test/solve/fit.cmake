include(${UTILS}/run.cmake)

function(expect_fit side fit)
    file(WRITE "${WORK}/side.mps" "NAME          side
ROWS
 N  cost
 L  limit
COLUMNS
    MARKER                 'MARKER'                 'INTORG'
    x         cost        -1.0   limit        1e-4
    MARKER                 'MARKER'                 'INTEND'
RHS
    rhs       limit       ${side}
BOUNDS
 UP bnd       x            10.0
ENDATA
")
    run(0 solve side.mps)
    expect_match("${out}" "^termination optimal\nprimal feas\ndual feas\nclaim global\nfit ${fit}\nobjective -3\n")
endfunction()

expect_fit(0.0003005 exact)
expect_fit(0.0002995 tol)
