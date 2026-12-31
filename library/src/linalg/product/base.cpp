#include "linalg/product/cells.hpp"
#include "linalg/product/lanes.hpp"

namespace biyos::linalg
{

namespace
{

constexpr Cell kOne[] = {cell<2, 1, 1>, cell<2, 2, 1>, cell<2, 4, 1>, cell<2, 8, 1>};
constexpr Cell kTwo[] = {cell<2, 1, 2>, cell<2, 2, 2>, cell<2, 4, 2>, cell<2, 8, 2>};
constexpr Pass kPasses[] = {pass<2, 1>, pass<2, 2>};

}

constinit const Cells kBaseCells = {.one = kOne,
                                    .two = kTwo,
                                    .passes = kPasses,
                                    .pack = pack<2, 8>};

}
