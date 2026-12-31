#include "linalg/product/cells.hpp"
#include "linalg/product/lanes.hpp"

#include <cstddef>
#include <utility>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kHeight = 16;
constexpr auto kOne = cells_of<4, 1>(std::make_index_sequence<kHeight>());
constexpr auto kTwo = cells_of<4, 2>(std::make_index_sequence<kHeight>());
constexpr Pass kPasses[] = {pass<4, 1>, pass<4, 2>};

}

constinit const Cells kAvx2Cells = {.one = kOne,
                                    .two = kTwo,
                                    .passes = kPasses,
                                    .pack = pack<4, kHeight>};

}
