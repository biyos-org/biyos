include(${CMAKE_CURRENT_LIST_DIR}/utils/run.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/utils/samples.cmake)

set(families variables functions constraints objectives indicators sos piecewise cones complementarity)

function(expect_counts)
    set(wanted "")
    foreach(family count IN ZIP_LISTS families ARGN)
        string(APPEND wanted "${family} ${count}\n")
    endforeach()
    if(NOT out STREQUAL wanted)
        message(FATAL_ERROR "check printed\n${out}instead of\n${wanted}")
    endif()
endfunction()

file(WRITE "${WORK}/two.mps" [=[NAME          two
ROWS
 N  cost
 L  limit
 G  floor
COLUMNS
    x         cost         1.0   limit        1.0
    y         cost         2.0   floor        1.0
    z         limit        1.0   floor        1.0
RHS
    rhs       limit        4.0   floor        1.0
ENDATA
]=])
run(0 check two.mps)
expect_counts(3 3 2 1 0 0 0 0 0)

file(WRITE "${WORK}/small.txt" "${small_fixed}")
run(0 check --format fixmps small.txt)
expect_counts(2 4 3 1 0 0 0 0 0)

file(WRITE "${WORK}/curved.nl" [=[g3 1 1 0
 2 1 1 0 0
 1 0
 0 0
 1 0 0
 0 0 0 1
 0 0 0 0 0
 2 1
 0 0
 0 0 0 0 0
C0
o41
v0
O0 0
n0
r
1 1
b
3
3
k1
1
J0 2
0 0
1 1
G0 1
1 1
]=])
run(0 check curved.nl)
expect_counts(2 2 1 1 0 0 0 0 0)

file(WRITE "${WORK}/cone.cbf" [=[VER
3

OBJSENSE
MIN

VAR
3 1
Q 3

CON
1 1
L= 1

OBJACOORD
1
1 1

ACOORD
1
0 0 1

BCOORD
1
0 -1
]=])
run(0 check cone.cbf)
expect_counts(3 5 1 1 0 0 0 1 0)

file(WRITE "${WORK}/every.bys" [=[BIYOS 1
VARIABLES 9
bin 0 1
bin 0 1
bin 0 1
bin 0 1
cont 0 10
cont 0 10
cont 0 10
cont 0 10
cont 0 10
FUNCTIONS 8
0
0
0
0
0
0
0
0
LINEAR 8
0 0 1
1 1 1
2 2 1
3 3 1
4 4 1
5 5 1
6 6 1
7 7 1
PIECEWISE 6
2 0 0 1 1
2 0 0 1 2
2 0 0 1 3
2 0 0 1 4
2 0 0 1 5
2 0 0 1 6
CONSTRAINTS 2
1 -inf 4
2 -inf 4
OBJECTIVES 1
0 min 0 1 0 0
INDICATORS 4
0 1 3 -inf 3
1 1 4 -inf 3
2 1 5 -inf 3
3 1 6 -inf 3
SETS 5
one 2 4 1 5 2
one 2 5 1 6 2
two 2 6 1 7 2
two 2 7 1 8 2
one 2 4 1 8 2
CONES 3
soc 2 3 4 0
soc 2 5 6 0
soc 2 7 3 0
COMPLEMENTS 7
0 0 inf 1
1 0 inf 2
2 0 inf 3
3 0 inf 4
4 0 inf 5
5 0 inf 6
6 0 inf 7
END
]=])
run(0 check every.bys)
expect_counts(9 8 2 1 4 5 6 3 7)

file(WRITE "${WORK}/bare.mps" "${bare_mps}")
run(0 check bare.mps)
expect_counts(1 2 1 1 0 0 0 0 0)
expect_match("${err}" "warning io: [^\n]*the file has no RHS section")

file(WRITE "${WORK}/broken.mps" [=[NAME          broken
ROWS
 N  cost
COLUMNS
    x         nowhere      1.0
ENDATA
]=])
run(1 check broken.mps)
expect_match("${err}" "bad file: file 'broken.mps' line 5: unknown row 'nowhere'")
if(NOT out STREQUAL "")
    message(FATAL_ERROR "a failed check printed: ${out}")
endif()
