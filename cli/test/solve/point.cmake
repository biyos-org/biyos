include(${UTILS}/run.cmake)
include(${UTILS}/samples.cmake)
include(${UTILS}/models.cmake)

set(number "-?[0-9][0-9.e+-]*")

file(WRITE "${WORK}/small.mps" "${small_mps}")
run(0 solve small.mps -o small.txt)
file(READ "${WORK}/small.txt" point)
expect_match("${point}" "^x 0 3\\.33333[0-9e+-]* x
x 1 3\\.33333[0-9e+-]* y
conmul 0 ${number} limit
conmul 1 ${number} floor
conmul 2 ${number} balance
varmul 0 ${number} x
varmul 1 ${number} y
$")

file(WRITE "${WORK}/curve.bys" "${curve_bys}")
run(0 -o curve.txt solve curve.bys)
file(READ "${WORK}/curve.txt" point)
set(unnamed "${number} \n")
expect_match("${point}" "^x 0 0\\.693147[0-9e+-]* x\nx 1 ${unnamed}conmul 0 ${unnamed}varmul 0 ${number} x\nvarmul 1 ${unnamed}$")

run(1 solve curve.bys -o missing/curve.txt)
expect_match("${err}" "cannot write 'missing/curve.txt'")

run(2 solve curve.bys -o)
expect_match("${err}" "-o needs a value")
