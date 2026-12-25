include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")

run(0 solve curve.bys)
expect_match("${out}" "^termination local\nprimal feas\ndual feas\nclaim local\nfit none\nobjective 0\\.613705")

run(0 solve curve.bys maxiter=1)
expect_match("${out}" "^termination iterlim\nprimal feas\ndual infeas\n")
