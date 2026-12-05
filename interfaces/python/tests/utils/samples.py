LP_MPS = """\
* A small linear program
NAME          small
ROWS
 N  cost
 L  limit
 G  floor
 E  balance
COLUMNS
    x         cost         1.0   limit        2.0
    x         balance      1.0
    y         cost        -3.5   floor        1.0
    y         limit        1.0   balance     -1.0
RHS
    rhs       cost         4.0   limit       10.0
    rhs       floor        2.0
ENDATA
"""

ROWS_MPS = """\
NAME
ROWS
 N  first
 L  cap
 N  second
 N  third
COLUMNS
    x         first        1.0   second       2.0
    x         cap          1.0   third        3.0
RHS
    rhs       cap          1.0   second       5.0
ENDATA
"""

STRUCTURE_MPS = """\
NAME          structure
ROWS
 N  cost
 E  balance
 L  cap
 G  floor
COLUMNS
    x         cost         1.0   balance      1.0
    x         cap          1.0   floor        1.0
    y         cost         2.0   cap          1.0
    z         cost        -1.0   floor        2.0
    b         cost         3.0
RHS
    rhs       balance      2.0   cap          4.0
    rhs       floor        1.0
BOUNDS
 BV bnd       b
 UP bnd       x            4.0
SOS
 S1 pick
    x         1.5
    y         3.0
 S2
    y         1.0
    z         2.0
INDICATORS
 IF cap       b            1
 IF floor     b            0
ENDATA
"""

LP_NL = """\
g3 1 1 0
 2 2 1 0 1
 0 0
 0 0
 0 0 0
 0 0 0 1
 0 0 0 0 0
 4 2
 0 0
 0 0 0 0 0
C0
n0
C1
n0
O0 0
n1
r
2 1
4 0
b
0 0 10
2 0
k1
2
J0 2
0 1
1 1
J1 2
0 1
1 -1
G0 2
0 2
1 3
"""


def written(path, text):
    path.write_text(text)
    return path

CONE_CBF = """\
VER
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
0 1.0

ACOORD
2
0 1 1.0
0 2 1.0

BCOORD
1
0 -1.0
"""
