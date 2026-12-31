#include "linalg/product/cells.hpp"
#include "linalg/product/lanes.hpp"

#include <cstddef>
#include <utility>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kHeight = 8;
constexpr auto kOne = cells_of<2, 1>(std::make_index_sequence<kHeight>());
constexpr auto kTwo = cells_of<2, 2>(std::make_index_sequence<kHeight>());
constexpr Pass kPasses[] = {pass<2, 1>, pass<2, 2>};

}

constinit const Cells kBaseCells = {.one = kOne,
                                    .two = kTwo,
                                    .passes = kPasses,
                                    .pack = pack<2, kHeight>};

}
