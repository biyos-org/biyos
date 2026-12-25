#include "boxes.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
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
using biyos::kInfinity;
using biyos::Real;
using biyos::test::Box;
using biyos::test::draw_from;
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

Interval part_of(Interval box, Engine &engine)
{
    const Real first = draw_from(box, engine);
    const Real last = draw_from(box, engine);
    const std::array parts{
        box,
        Interval::point(first),
        Interval(first, box.upper()),
        Interval((std::min)(first, last), (std::max)(first, last)),
    };
    return parts[pick(engine, parts.size())];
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

std::vector<Real> biyos::test::draw_from(const Box &box, Engine &engine)
{
    std::vector<Real> x;
    for (const Interval side : box)
    {
        x.push_back(draw_from(side, engine));
    }
    return x;
}

Box biyos::test::draw_part(const Box &box, Engine &engine)
{
    Box part;
    for (const Interval side : box)
    {
        part.push_back(part_of(side, engine));
    }
    return part;
}

std::vector<Interval> biyos::test::edge_boxes(Real size)
{
    const Real next = std::nextafter(size, kInfinity);
    return {
        Interval::empty(),
        Interval::entire(),
        Interval::point(size),
        Interval::point(0.0),
        Interval::point(-0.0),
        {size, kInfinity},
        {-kInfinity, -size},
        {-kInfinity, 0.0},
        {-0.0, kInfinity},
        {0.0, size},
        {-0.0, size},
        {-size, 0.0},
        {-size, -0.0},
        {size, next},
        {-next, -size},
        {-size, 2 * size},
    };
}

std::vector<Real> biyos::test::probes_of(Interval box, Real size)
{
    std::vector<Real> probes;
    if (box.is_empty())
    {
        return probes;
    }
    for (const Real ratio : {-1e6, -1.0, -0.75, -0.1, 0.0, 1.0 / 3, 0.5, 1.0, 1.5, 1e6})
    {
        probes.push_back(std::clamp(ratio * size, box.lower(), box.upper()));
    }
    return probes;
}
