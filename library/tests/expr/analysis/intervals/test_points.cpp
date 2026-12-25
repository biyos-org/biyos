#include "bounds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "random.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::Bits;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Real;
using biyos::test::Engine;
using biyos::test::interval_text;
using biyos::test::pick;
using biyos::test::same;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr std::size_t kDraws = 200000;

std::vector<Real> special_values()
{
    std::vector<Real> values{0.0, 0x1p-1074, 0x1p-1073, 0x1p-1022, 0x1p-538, 1e-200, 0.1};
    for (const Real value : {1.0, 1.1, 1.5, 3.0, 1e200, 0x1p1023, kInfinity})
    {
        values.push_back(std::nextafter(value, 0.0));
        values.push_back(value);
        values.push_back(std::nextafter(value, kInfinity));
    }
    const std::size_t n = values.size();
    for (std::size_t k = 0; k < n; ++k)
    {
        values.push_back(-values[k]);
    }
    values.push_back(kNan);
    return values;
}

Real draw(Engine &engine, const std::vector<Real> &values)
{
    return pick(engine, 2) == 0 ? values[pick(engine, values.size())]
                                : std::bit_cast<Real>(Bits{engine()});
}

void check(Interval value, Real point)
{
    const Interval whole = Interval::point(point);
    EXPECT_TRUE(same(value * point, whole * value)) << interval_text(value) << " * " << point;
    EXPECT_TRUE(same(value / point, value / whole)) << interval_text(value) << " / " << point;
}

}

TEST(PointTest, Specials)
{
    const std::vector<Real> values = special_values();
    for (const Real point : values)
    {
        check(Interval::empty(), point);
        for (const Real lower : values)
        {
            for (const Real upper : values)
            {
                check({lower, upper}, point);
            }
        }
    }
}

TEST(PointTest, Draws)
{
    const std::vector<Real> values = special_values();
    Engine engine(7);
    for (std::size_t k = 0; k < kDraws; ++k)
    {
        const Real lower = draw(engine, values);
        const Real upper = draw(engine, values);
        check({lower, upper}, draw(engine, values));
    }
}
