#pragma once

#include <string_view>

namespace biyos::test
{

inline constexpr std::string_view kExponentialCbfFile =
    R"(# File written using this version of the Conic Benchmark Format:
#     | Version 3.
VER
3

# The sense of the objective is:
#     | Minimize.
OBJSENSE
MIN

VAR
4 1
F 4

CON
7 3
L= 1
Q 3
EXP 3

OBJACOORD
2
0 1.0
3 -1.0

ACOORD
7
0 0 1.0
0 1 2.0
0 2 -1.0
2 0 1.0
3 1 1.0
4 2 1.0
6 3 1.0

BCOORD
2
1 5.0
5 1.0
)";

inline constexpr std::string_view kPowerCbfFile = R"(VER
3

POWCONES
2 4
2
8.0
1.0
2
1.0
1.0

OBJSENSE
MAX

VAR
3 1
@1:POW 3

CON
6 2
@0:POW 3
@0:POW 3

OBJACOORD
1
2 1.0

ACOORD
6
1 0 1.0
2 0 1.0
2 1 1.0
4 1 1.0
5 0 1.0
5 1 1.0

BCOORD
2
0 1.0
3 1.0
)";

inline constexpr std::string_view kSequenceCbfFile = R"(VER
3

OBJSENSE
MAX

VAR
2 1
L+ 2

CON
2 2
L- 1
L+ 1

OBJACOORD
2
0 1.0
1 0.64

ACOORD
4
0 0 50.0
1 0 3.0
0 1 31.0
1 1 -2.0

BCOORD
2
0 -250.0
1 4.0

# New problem instance defined in terms of changes.
CHANGE
OBJACOORD
2
0 1.11
1 0.76
)";

inline constexpr std::string_view kMixedCbfFile = R"(VER
3

POW*CONES
1 2
2
0.25
0.75

OBJSENSE
MIN

VAR
6 3
L= 1
QR 3
L+ 2

INT
2
0
5

CON
6 3
F 1
EXP* 3
@0:POW* 2

OBJACOORD
1
4 2.5

OBJBCOORD
-1.5

ACOORD
6
0 1 1.0
1 4 1.0
2 5 -1.0
3 0 1.0
4 4 1.0
5 5 1.0

BCOORD
1
3 2.0
)";

inline constexpr std::string_view kSemidefiniteCbfFile = R"(VER
3

OBJSENSE
MIN

PSDVAR
1
2

VAR
1 1
F 1

PSDCON
1
2

CON
1 1
L= 1

OBJFCOORD
2
0 0 0 1
0 1 0 0.5

OBJACOORD
1
0 2

FCOORD
3
0 0 0 0 1
0 0 1 0 1
0 0 1 1 1

ACOORD
1
0 0 -1

BCOORD
1
0 -3

HCOORD
2
0 0 0 0 1
0 0 1 0 0.25

DCOORD
2
0 0 0 -1
0 1 1 2

)";

}
