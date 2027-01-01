#pragma once

#include "linalg/symbolic/merge.hpp"

namespace biyos::test
{

inline constexpr linalg::symbolic::Costs kUnmerged{.front = 0,
                                                   .block = 0,
                                                   .addition = 0,
                                                   .fill = 0,
                                                   .solve = 0};
inline constexpr linalg::symbolic::Costs kModest{.front = 60,
                                                 .block = 4,
                                                 .addition = 2,
                                                 .fill = 4,
                                                 .solve = 1};
inline constexpr linalg::symbolic::Costs kCosts[] = {kUnmerged, kModest, {}};

}
