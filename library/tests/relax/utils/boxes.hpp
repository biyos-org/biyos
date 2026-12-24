#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "random.hpp"

#include <vector>

namespace biyos::test
{

using Box = std::vector<Interval>;

inline constexpr Real kCap = 0x1p26;

Interval draw_box(Engine &engine);
std::vector<Real> points_of(Interval box, Engine &engine);
Real draw_from(Interval box, Engine &engine);
std::vector<Real> draw_from(const Box &box, Engine &engine);
Box draw_part(const Box &box, Engine &engine);

}
