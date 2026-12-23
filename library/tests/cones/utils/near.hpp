#pragma once

#include "core/numbers.hpp"
#include "points.hpp"

#include <array>

namespace biyos::test
{

struct Edge
{
    Real gap;
    Real ratio;
};

inline constexpr std::array kGaps{1e-3, 1e-6, 1e-9, 1e-12};
inline constexpr std::array kRatios{1.0, 1e4, 1e-4, 1e8, 1e-8};

Reals near_point(const Shape &shape, const Edge &edge, Engine &engine);

}
