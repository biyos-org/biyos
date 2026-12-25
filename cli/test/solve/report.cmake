include(${UTILS}/run.cmake)
include(${UTILS}/samples.cmake)

file(WRITE "${WORK}/small.mps" "${small_mps}")

run(0 solve small.mps)
expect_match("${out}" "^termination local
primal feas
dual feas
claim local
fit none
objective -12\\.33333[0-9e+-]*
test feasibility pass [^ ]+ [^ ]+
test stationarity pass [^ ]+ [^ ]+
test complementarity pass [^ ]+ [^ ]+
test gap pass [^ ]+ [^ ]+
test certificate fail [^ ]+ [^ ]+
test iterations fail [0-9]+ 3000
test deadline fail - -
$")

run(0 solve small.mps maxiter=1)
expect_match("${out}" "^termination iterlim\n.*claim none\n.*test iterations pass 1 1\n")
