#include "linalg/product/cells.hpp"
#include "linalg/product/lanes.hpp"

namespace biyos::linalg
{

namespace
{

constexpr Cell kOne[] = {cell<4, 1, 1>,
                         cell<4, 2, 1>,
                         cell<4, 4, 1>,
                         cell<4, 8, 1>,
                         cell<4, 16, 1>};
constexpr Cell kTwo[] = {cell<4, 1, 2>,
                         cell<4, 2, 2>,
                         cell<4, 4, 2>,
                         cell<4, 8, 2>,
                         cell<4, 16, 2>};
constexpr Pass kPasses[] = {pass<4, 1>, pass<4, 2>};

}

constinit const Cells kAvx2Cells = {.one = kOne,
                                    .two = kTwo,
                                    .passes = kPasses,
                                    .pack = pack<4, 16>};

}
