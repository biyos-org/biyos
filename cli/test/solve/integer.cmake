include(${UTILS}/run.cmake)

file(WRITE "${WORK}/bag.mps" [=[NAME          bag
ROWS
 N  cost
 L  limit
COLUMNS
    MARKER                 'MARKER'                 'INTORG'
    x         cost        -5.0   limit        6.0
    y         cost        -4.0   limit        4.0
    MARKER                 'MARKER'                 'INTEND'
    z         cost        -1.0   limit        2.0
RHS
    rhs       limit       21.0
BOUNDS
 UP bnd       x            4.0
 BV bnd       y
 UP bnd       z            2.0
ENDATA
]=])

run(0 solve bag.mps -o bag.txt)
expect_match("${out}" "^termination optimal\nprimal feas\ndual feas\nclaim global\nfit [a-z]+\nobjective -16\\.[45]")
expect_match("${out}" "\ntest optgap pass ")
file(READ "${WORK}/bag.txt" point)
expect_match("${point}" "^x 0 3 x\nx 1 0 y\nx 2 1\\.[45][0-9]* z\n")

run(0 solve bag.mps maxnodes=1)
expect_match("${out}" "^termination nodelim\n")
expect_match("${out}" "\ntest nodes [a-z]+ 1 1\n")
