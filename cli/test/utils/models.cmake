set(curve_bys [=[BIYOS 1
VARIABLES 2
cont -10 10
cont 0 4
FUNCTIONS 2
0
0
LINEAR 3
0 0 -2
0 1 1
1 0 1
EXPRESSIONS 1
0 2
var 0
exp 1
CONSTRAINTS 1
1 -inf 4
OBJECTIVES 1
0 min 0 1 0 0
NAMES variable 1
0 x
END
]=])

set(bowl_nl [=[g3 1 1 0
 2 1 1 0 0
 0 1
 0 0
 0 2 0
 0 0 0 1
 0 0 0 0 0
 2 2
 0 0
 0 0 0 0 0
C0
n0
O0 0
o0
o5
o0
v0
n-1
n2
o5
o0
v1
n-2
n2
r
1 2
b
3
3
k1
1
J0 2
0 1
1 1
G0 2
0 0
1 0
]=])

function(market_split out)
    set(state 1)
    set(entries "")
    set(sides "")
    foreach(row RANGE 3)
        set(total 0)
        foreach(column RANGE 39)
            math(EXPR state "${state} * 48271 % 2147483647")
            math(EXPR weight "1 + ${state} % 99")
            math(EXPR total "${total} + ${weight}")
            string(APPEND entries "${row} ${column} ${weight}\n")
        endforeach()
        math(EXPR half "${total} / 2")
        string(APPEND sides "${row} ${half} ${half}\n")
    endforeach()
    string(REPEAT "bin 0 1\n" 40 variables)
    string(REPEAT "0\n" 4 functions)
    string(CONCAT text
        "BIYOS 1\nVARIABLES 40\n${variables}FUNCTIONS 4\n${functions}"
        "LINEAR 160\n${entries}CONSTRAINTS 4\n${sides}END\n")
    set(${out} "${text}" PARENT_SCOPE)
endfunction()
