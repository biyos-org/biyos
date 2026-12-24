#include "boxes.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "random.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{

using biyos::Interval;
using biyos::is_zero;
using biyos::Real;
using biyos::test::Engine;
using biyos::test::kCap;
using biyos::test::pick;
using biyos::test::unit;

constexpr std::size_t kSpecials = 6;
constexpr std::array<Real, kSpecials> kSpecial{0.0, 0.1, 1.0, 1.0 / 3, 0x1p-24, kCap};
constexpr int kLowest = -24;
constexpr std::size_t kExponents = 51;
constexpr int kDraws = 4;
constexpr Real kFar = 0x1p30;

Real magnitude(Engine &engine)
{
    if (pick(engine, 4) == 0)
    {
        return kSpecial[pick(engine, kSpecials)];
    }
    return std::ldexp(unit(engine), kLowest + static_cast<int>(pick(engine, kExponents)));
}

Real endpoint(Engine &engine)
{
    const Real size = magnitude(engine);
    return pick(engine, 2) == 0 ? size : -size;
}

Real beside(Real end, Real other)
{
    return is_zero(end) ? end : std::nextafter(end, other);
}

}

Interval biyos::test::draw_box(Engine &engine)
{
    const Real first = endpoint(engine);
    const bool point = pick(engine, 8) == 0;
    const Real last = point ? first : endpoint(engine);
    return {(std::min)(first, last), (std::max)(first, last)};
}

std::vector<Real> biyos::test::points_of(Interval box, Engine &engine)
{
    const Real lower = box.lower();
    const Real upper = box.upper();
    std::vector<Real> points{lower,
                             upper,
                             beside(lower, upper),
                             beside(upper, lower),
                             std::clamp(0.0, lower, upper)};
    for (int k = 0; k < kDraws; ++k)
    {
        points.push_back(std::clamp(lower + (upper - lower) * unit(engine), lower, upper));
    }
    return points;
}

Real biyos::test::draw_from(Interval box, Engine &engine)
{
    const std::vector<Real> points = points_of(meet(box, {-kFar, kFar}), engine);
    return points[pick(engine, points.size())];
}
