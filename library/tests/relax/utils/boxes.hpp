#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "random.hpp"

#include <array>
#include <vector>

namespace biyos::test
{

using Box = std::vector<Interval>;

inline constexpr Real kCap = 0x1p26;

struct Scale
{
    Real size;
    Real lift;
};

inline constexpr std::array<Scale, 3> kScales{{
    {.size = 1.0, .lift = 0x1p300},
    {.size = 1e300, .lift = 0x1p-600},
    {.size = 1e-300, .lift = 0x1p600},
}};

Interval draw_box(Engine &engine);
std::vector<Real> points_of(Interval box, Engine &engine);
Real draw_from(Interval box, Engine &engine);
std::vector<Real> draw_from(const Box &box, Engine &engine);
Box draw_part(const Box &box, Engine &engine);
std::vector<Interval> edge_boxes(Real size);
std::vector<Real> probes_of(Interval box, Real size);

}
