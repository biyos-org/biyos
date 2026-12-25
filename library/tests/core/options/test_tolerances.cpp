#include "core/env/env.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/options/settings.hpp"
#include "exact.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <vector>

namespace
{

using biyos::Band;
using biyos::double_rule;
using biyos::Env;
using biyos::kRoundoff;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Settings;
using biyos::Tolerances;
using biyos::test::compare_tolerances;
using biyos::test::exact_sign;
using biyos::test::Term;
using biyos::test::tolerances_of;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kLargest = (std::numeric_limits<Real>::max)();
constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();
constexpr Real kSlack = 5.0;
constexpr int kExponents = 1000;
constexpr int kModest = 300;
constexpr int kDraws = 2000;
constexpr std::uint64_t kSeed = 20261223;

Tolerances defaults()
{
    Env env;
    return Tolerances(Lookup(Options(env)));
}

Tolerances uniform(Real value)
{
    Env env;
    Options options(env);
    for (const Option option :
         {Option::FeasAbs, Option::FeasRel, Option::CmpAbs, Option::CmpRel, Option::ZeroTol})
    {
        options.set_double(option, value);
    }
    options.set_double(Option::IntTol, (std::min)(value, double_rule(Option::IntTol).upper));
    return Tolerances(Lookup(options));
}

Real drawn(std::mt19937_64 &random, int least, int most)
{
    std::uniform_int_distribution<int> exponent(least, most);
    std::uniform_real_distribution<Real> fraction(-1.0, 1.0);
    return std::ldexp(fraction(random), exponent(random));
}

Real drawn_bound(std::mt19937_64 &random)
{
    return drawn(random, -kExponents, kExponents);
}

Band drawn_band(std::mt19937_64 &random)
{
    return {.absolute = std::abs(drawn_bound(random)), .relative = std::abs(drawn_bound(random))};
}

Band modest_band(std::mt19937_64 &random)
{
    return {.absolute = std::abs(drawn(random, -kModest, 0)),
            .relative = std::abs(drawn(random, -kModest, 0))};
}

bool reaches(const Tolerances &tolerances, Real side, Real x, Real bound, Band own)
{
    return side > 0.0 ? tolerances.satisfies_upper(x, bound, own)
                      : tolerances.satisfies_lower(-x, -bound, own);
}

Real last_accepted(const Tolerances &tolerances, Real side, Real bound, Band own)
{
    if (reaches(tolerances, side, kLargest, bound, own))
    {
        return kLargest;
    }
    Real inside = bound;
    Real outside = kLargest;
    while (std::nextafter(inside, outside) < outside)
    {
        const Real middle = std::midpoint(inside, outside);
        (reaches(tolerances, side, middle, bound, own) ? inside : outside) = middle;
    }
    return inside;
}

int excess_sign(Real x, Real bound, Band own)
{
    const Real scale = Tolerances::scale_of(bound);
    const std::array absolute{Term{x, 1.0}, Term{bound, -1.0}, Term{own.absolute, -1.0}};
    const std::array relative{Term{x, 1.0}, Term{bound, -1.0}, Term{own.relative, -scale}};
    return (std::min)(exact_sign(absolute), exact_sign(relative));
}

void expect_sides(const Tolerances &tolerances, Real bound, Band own)
{
    SCOPED_TRACE(bound);
    const Tolerances::Range assured = tolerances.assured(-bound, bound, own);
    const Tolerances::Range accepted = tolerances.accepted(-bound, bound, own);
    const Real reach = Tolerances::scale_of(bound) + tolerances.allowance(bound, own);
    EXPECT_EQ(assured.lower, -assured.upper);
    EXPECT_GE(assured.upper, bound);
    EXPECT_LE(excess_sign(assured.upper, bound, own), 0);
    EXPECT_GE(excess_sign(accepted.upper, bound, own), 0);
    EXPECT_LE(accepted.upper - assured.upper, kSlack * kEpsilon * reach);
}

void expect_edges(const Tolerances &tolerances, Real bound, Band own)
{
    const Tolerances::Range accepted = tolerances.accepted(-bound, bound, own);
    const Real reach = Tolerances::scale_of(bound) + tolerances.allowance(bound, own);
    for (const Real side : {-1.0, 1.0})
    {
        const Real edge = side > 0.0 ? accepted.upper : -accepted.lower;
        const Real last = last_accepted(tolerances, side, bound, own);
        EXPECT_LE(last, edge) << side << " " << bound;
        EXPECT_LE(edge - last, kSlack * kEpsilon * reach) << side << " " << bound;
    }
}

}

TEST(ToleranceTest, NearZero)
{
    const Tolerances tolerances = defaults();
    EXPECT_TRUE(tolerances.is_zero(0.0));
    EXPECT_TRUE(tolerances.is_zero(-0.0));
    EXPECT_TRUE(tolerances.is_zero(5e-10));
    EXPECT_TRUE(tolerances.is_zero(-5e-10));
    EXPECT_FALSE(tolerances.is_zero(2e-9));
    EXPECT_FALSE(tolerances.is_zero(-2e-9));

    EXPECT_TRUE(tolerances.approx_equal(0.0, 5e-7));
    EXPECT_TRUE(tolerances.approx_equal(-4e-7, 4e-7));
    EXPECT_TRUE(tolerances.approx_equal(1e-12, 1e-7));
    EXPECT_FALSE(tolerances.approx_equal(0.0, 2e-6));
    EXPECT_FALSE(tolerances.approx_equal(-1e-6, 1e-6));

    EXPECT_TRUE(tolerances.satisfies_lower(1.0, 0.0));
    EXPECT_TRUE(tolerances.satisfies_lower(-5e-7, 0.0));
    EXPECT_FALSE(tolerances.satisfies_lower(-2e-6, 0.0));
    EXPECT_TRUE(tolerances.satisfies_upper(-1.0, 0.0));
    EXPECT_TRUE(tolerances.satisfies_upper(5e-7, 0.0));
    EXPECT_FALSE(tolerances.satisfies_upper(2e-6, 0.0));

    EXPECT_TRUE(tolerances.is_integral(0.0));
    EXPECT_TRUE(tolerances.is_integral(5e-6));
    EXPECT_TRUE(tolerances.is_integral(-5e-6));
    EXPECT_TRUE(tolerances.is_integral(1.0 - 5e-6));
    EXPECT_FALSE(tolerances.is_integral(2e-5));
    EXPECT_FALSE(tolerances.is_integral(0.5));
}

TEST(ToleranceTest, LargeMagnitude)
{
    const Tolerances tolerances = defaults();
    EXPECT_FALSE(tolerances.is_zero(1e9));
    EXPECT_FALSE(tolerances.is_zero(-kLargest));

    EXPECT_TRUE(tolerances.approx_equal(1e9, 1e9 + 500.0));
    EXPECT_TRUE(tolerances.approx_equal(-1e9 - 500.0, -1e9));
    EXPECT_FALSE(tolerances.approx_equal(1e9, 1e9 + 2000.0));
    EXPECT_TRUE(tolerances.approx_equal(kLargest, kLargest));
    EXPECT_FALSE(tolerances.approx_equal(kLargest, -kLargest));

    EXPECT_TRUE(tolerances.satisfies_lower(1e9 - 500.0, 1e9));
    EXPECT_FALSE(tolerances.satisfies_lower(1e9 - 2000.0, 1e9));
    EXPECT_TRUE(tolerances.satisfies_upper(-1e9 + 500.0, -1e9));
    EXPECT_FALSE(tolerances.satisfies_upper(-1e9 + 2000.0, -1e9));
    EXPECT_FALSE(tolerances.satisfies_lower(-kLargest, kLargest));
    EXPECT_FALSE(tolerances.satisfies_upper(kLargest, -kLargest));

    EXPECT_TRUE(tolerances.is_integral(1e15));
    EXPECT_TRUE(tolerances.is_integral(-kLargest));
    EXPECT_FALSE(tolerances.is_integral(1e15 + 0.5));
    EXPECT_FALSE(tolerances.is_integral(-1e15 - 0.5));
}

TEST(ToleranceTest, Infinity)
{
    const Tolerances tolerances = defaults();
    EXPECT_FALSE(tolerances.is_zero(kInfinity));
    EXPECT_FALSE(tolerances.is_zero(-kInfinity));

    EXPECT_TRUE(tolerances.approx_equal(kInfinity, kInfinity));
    EXPECT_TRUE(tolerances.approx_equal(-kInfinity, -kInfinity));
    EXPECT_FALSE(tolerances.approx_equal(kInfinity, -kInfinity));
    EXPECT_FALSE(tolerances.approx_equal(kInfinity, kLargest));
    EXPECT_FALSE(tolerances.approx_equal(0.0, -kInfinity));

    for (const Real x : {-kInfinity, -kLargest, 0.0, kLargest, kInfinity})
    {
        EXPECT_TRUE(tolerances.satisfies_lower(x, -kInfinity));
        EXPECT_TRUE(tolerances.satisfies_upper(x, kInfinity));
    }
    for (const Real x : {-kLargest, 0.0, kLargest})
    {
        EXPECT_FALSE(tolerances.satisfies_lower(x, kInfinity));
        EXPECT_FALSE(tolerances.satisfies_upper(x, -kInfinity));
    }
    EXPECT_FALSE(tolerances.satisfies_lower(-kInfinity, kInfinity));
    EXPECT_FALSE(tolerances.satisfies_upper(kInfinity, -kInfinity));
    EXPECT_TRUE(tolerances.satisfies_lower(kInfinity, kInfinity));
    EXPECT_TRUE(tolerances.satisfies_upper(-kInfinity, -kInfinity));
    EXPECT_TRUE(tolerances.satisfies_lower(kInfinity, 0.0));
    EXPECT_FALSE(tolerances.satisfies_lower(-kInfinity, 0.0));
    EXPECT_TRUE(tolerances.satisfies_upper(-kInfinity, 0.0));
    EXPECT_FALSE(tolerances.satisfies_upper(kInfinity, 0.0));

    EXPECT_FALSE(tolerances.is_integral(kInfinity));
    EXPECT_FALSE(tolerances.is_integral(-kInfinity));

    const Tolerances loose = uniform(kInfinity);
    EXPECT_FALSE(loose.satisfies_lower(kLargest, kInfinity));
    EXPECT_FALSE(loose.satisfies_upper(-kLargest, -kInfinity));
    EXPECT_FALSE(loose.satisfies_lower(-kInfinity, 0.0));
    EXPECT_FALSE(loose.satisfies_lower(-kInfinity, -kLargest));
    EXPECT_FALSE(loose.satisfies_upper(kInfinity, 0.0));
    EXPECT_FALSE(loose.satisfies_upper(kInfinity, kLargest));
    EXPECT_TRUE(loose.satisfies_lower(kInfinity, 0.0));
    EXPECT_TRUE(loose.satisfies_upper(-kInfinity, 0.0));
    EXPECT_FALSE(loose.approx_equal(-kInfinity, 0.0));
}

TEST(ToleranceTest, NanFails)
{
    for (const Tolerances &tolerances : {defaults(), uniform(kInfinity)})
    {
        EXPECT_FALSE(tolerances.is_zero(kNan));
        EXPECT_FALSE(tolerances.approx_equal(kNan, kNan));
        EXPECT_FALSE(tolerances.approx_equal(kNan, 0.0));
        EXPECT_FALSE(tolerances.approx_equal(0.0, kNan));
        EXPECT_FALSE(tolerances.approx_equal(kNan, kInfinity));
        EXPECT_FALSE(tolerances.approx_equal(-kInfinity, kNan));
        EXPECT_FALSE(tolerances.at_most(kNan, kNan));
        EXPECT_FALSE(tolerances.at_most(kNan, 0.0));
        EXPECT_FALSE(tolerances.at_most(0.0, kNan));
        EXPECT_FALSE(tolerances.at_most(kNan, kInfinity));
        EXPECT_FALSE(tolerances.at_most(-kInfinity, kNan));
        for (const Real bound : {-kInfinity, 0.0, kInfinity})
        {
            EXPECT_FALSE(tolerances.satisfies_lower(kNan, bound));
            EXPECT_FALSE(tolerances.satisfies_upper(kNan, bound));
        }
        EXPECT_FALSE(tolerances.satisfies_lower(0.0, kNan));
        EXPECT_FALSE(tolerances.satisfies_upper(0.0, kNan));
        EXPECT_FALSE(tolerances.is_integral(kNan));
    }
}

TEST(ToleranceTest, AtMost)
{
    const Tolerances tolerances = defaults();
    EXPECT_TRUE(tolerances.at_most(1.0, 2.0));
    EXPECT_FALSE(tolerances.at_most(2.0, 1.0));
    EXPECT_TRUE(tolerances.at_most(-1.0, -1.0));
    EXPECT_TRUE(tolerances.at_most(5e-7, 0.0));
    EXPECT_TRUE(tolerances.at_most(1e-6, 0.0));
    EXPECT_FALSE(tolerances.at_most(std::nextafter(1e-6, 1.0), 0.0));
    EXPECT_TRUE(tolerances.at_most(0.0, -1e-6));
    EXPECT_FALSE(tolerances.at_most(0.0, -2e-6));
    EXPECT_TRUE(tolerances.at_most(1e9 + 500.0, 1e9));
    EXPECT_FALSE(tolerances.at_most(1e9 + 2000.0, 1e9));
    EXPECT_TRUE(tolerances.at_most(-1e9, -1e9 - 500.0));
    EXPECT_FALSE(tolerances.at_most(-1e9, -1e9 - 2000.0));

    for (const Real x : {-kInfinity, -kLargest, 0.0, kLargest, kInfinity})
    {
        EXPECT_TRUE(tolerances.at_most(-kInfinity, x));
        EXPECT_TRUE(tolerances.at_most(x, kInfinity));
    }
    EXPECT_FALSE(tolerances.at_most(kInfinity, kLargest));
    EXPECT_FALSE(tolerances.at_most(-kLargest, -kInfinity));
    EXPECT_FALSE(uniform(kInfinity).at_most(kInfinity, 0.0));

    const Tolerances exact = uniform(0.0);
    EXPECT_TRUE(exact.at_most(1.0, 1.0));
    EXPECT_FALSE(exact.at_most(std::nextafter(1.0, 2.0), 1.0));
}

TEST(ToleranceTest, Comparisons)
{
    Env env;
    Options options(env);
    options.set_double(Option::FeasAbs, 0.0);
    options.set_double(Option::FeasRel, 0.0);
    options.set_double(Option::CmpAbs, 0.5);
    const Tolerances wide(Lookup{options});
    EXPECT_FALSE(wide.approx_equal(1.0, 1.4));
    EXPECT_TRUE(wide.compares_equal(1.0, 1.4));
    EXPECT_TRUE(wide.compares_at_most(1.4, 1.0));
    EXPECT_FALSE(wide.compares_at_most(1.6, 1.0));
    const Tolerances exact = uniform(0.0);
    EXPECT_FALSE(exact.compares_equal(1.0, std::nextafter(1.0, 2.0)));
    EXPECT_TRUE(compare_tolerances(0.0, 0.0).approx_equal(1.0, 1.0 + 1e-9));
}

TEST(ToleranceTest, Looser)
{
    const std::array grid{
        -1e9,
        -2.0,
        -1.8,
        -1.0,
        -0.5,
        -1e-6,
        0.0,
        1e-6,
        0.5,
        1.0,
        1.4,
        1.8,
        2.0,
        1e9,
    };
    for (const Tolerances &tolerances : {defaults(), uniform(0.1), tolerances_of(0.0, 0.5)})
    {
        for (const Real x : grid)
        {
            for (const Real bound : grid)
            {
                if (tolerances.satisfies_upper(x, bound))
                {
                    EXPECT_TRUE(tolerances.at_most(x, bound)) << x << " below " << bound;
                }
                if (tolerances.satisfies_lower(x, bound))
                {
                    EXPECT_TRUE(tolerances.at_most(bound, x)) << x << " above " << bound;
                }
            }
        }
    }
    const Tolerances coarse = tolerances_of(0.0, 0.5);
    EXPECT_FALSE(coarse.satisfies_upper(1.8, 1.0));
    EXPECT_TRUE(coarse.at_most(1.8, 1.0));
    EXPECT_FALSE(coarse.satisfies_lower(-1.8, -1.0));
    EXPECT_TRUE(coarse.at_most(-1.0, -1.8));
}

TEST(ToleranceTest, ReadsOptions)
{
    Env env;
    Options options(env);
    options.set_double(Option::FeasAbs, 1e-2);
    options.set_double(Option::FeasRel, 1e-4);
    options.set_double(Option::IntTol, 0.1);
    options.set_double(Option::ZeroTol, 1e-3);
    const Tolerances tolerances{Lookup(options)};

    EXPECT_TRUE(tolerances.is_zero(5e-4));
    EXPECT_FALSE(tolerances.is_zero(2e-3));

    EXPECT_TRUE(tolerances.approx_equal(1.0, 1.005));
    EXPECT_FALSE(tolerances.approx_equal(1.0, 1.02));
    EXPECT_TRUE(tolerances.approx_equal(1e3, 1e3 + 0.05));
    EXPECT_FALSE(tolerances.approx_equal(1e3, 1e3 + 0.2));

    EXPECT_TRUE(tolerances.satisfies_lower(1.0 - 0.005, 1.0));
    EXPECT_FALSE(tolerances.satisfies_lower(1.0 - 0.02, 1.0));
    EXPECT_TRUE(tolerances.satisfies_upper(1e3 + 0.05, 1e3));
    EXPECT_FALSE(tolerances.satisfies_upper(1e3 + 0.2, 1e3));

    EXPECT_TRUE(tolerances.is_integral(2.05));
    EXPECT_FALSE(tolerances.is_integral(2.2));
}

TEST(ToleranceTest, Scale)
{
    const Tolerances fine = tolerances_of(0.0, 1e-3);
    EXPECT_TRUE(fine.approx_equal(0.0, 5e-4));
    EXPECT_TRUE(fine.approx_equal(5e-4, 0.0));
    EXPECT_FALSE(fine.approx_equal(0.0, 2e-3));
    EXPECT_TRUE(fine.satisfies_lower(-5e-4, 0.0));
    EXPECT_FALSE(fine.satisfies_lower(-2e-3, 0.0));
    EXPECT_TRUE(fine.satisfies_upper(5e-4, 0.0));
    EXPECT_FALSE(fine.satisfies_upper(2e-3, 0.0));

    const Tolerances coarse = tolerances_of(0.0, 0.5);
    EXPECT_TRUE(coarse.approx_equal(1.0, 1.9));
    EXPECT_TRUE(coarse.approx_equal(1.9, 1.0));
    EXPECT_FALSE(coarse.approx_equal(1.0, 2.1));
    EXPECT_TRUE(coarse.satisfies_lower(-1.4, -1.0));
    EXPECT_FALSE(coarse.satisfies_lower(-1.8, -1.0));
    EXPECT_TRUE(coarse.satisfies_upper(1.4, 1.0));
    EXPECT_FALSE(coarse.satisfies_upper(1.8, 1.0));
}

TEST(ToleranceTest, Interval)
{
    const Tolerances tolerances = defaults();
    const Band own;
    EXPECT_TRUE(tolerances.satisfies(-5e-7, 0.0, 1.0, own));
    EXPECT_FALSE(tolerances.satisfies(-2e-6, 0.0, 1.0, own));
    EXPECT_TRUE(tolerances.satisfies(5e-7, -1.0, 0.0, own));
    EXPECT_FALSE(tolerances.satisfies(2e-6, -1.0, 0.0, own));
    EXPECT_FALSE(tolerances.satisfies(0.5, 1.0, 0.0, own));
    const Band wide{.absolute = 1e-5, .relative = 0.0};
    EXPECT_TRUE(tolerances.satisfies(-2e-6, 0.0, 1.0, wide));
    EXPECT_TRUE(tolerances.satisfies(2e-6, -1.0, 0.0, wide));
}

TEST(ToleranceTest, Undefined)
{
    const Tolerances tolerances = defaults();
    const Band endless{.absolute = kInfinity, .relative = kInfinity};
    for (const Real value : {kInfinity, -kInfinity, kNan})
    {
        SCOPED_TRACE(value);
        for (const Band own : {Band{}, Band{0.0, 0.0}, endless})
        {
            EXPECT_TRUE(tolerances.satisfies(value, -kInfinity, kInfinity, own));
            EXPECT_FALSE(tolerances.satisfies(value, 5.17, kInfinity, own));
            EXPECT_FALSE(tolerances.satisfies(value, -kInfinity, 5.17, own));
            EXPECT_FALSE(tolerances.satisfies(value, 0.0, 5.17, own));
            EXPECT_FALSE(tolerances.satisfies(value, 0.0, 0.0, own));
            EXPECT_FALSE(tolerances.satisfies(value, -kLargest, kInfinity, own));
            EXPECT_FALSE(tolerances.satisfies(value, kInfinity, kInfinity, own));
            EXPECT_FALSE(tolerances.satisfies(value, -kInfinity, -kInfinity, own));
            EXPECT_FALSE(tolerances.satisfies(value, kNan, kInfinity, own));
        }
    }
}

TEST(ToleranceTest, Defined)
{
    const Tolerances tolerances = defaults();
    const Band own;
    for (const Real value : {0.0, kTiniest, kLargest, -kLargest})
    {
        SCOPED_TRACE(value);
        EXPECT_TRUE(tolerances.satisfies(value, -kInfinity, kInfinity, own));
        EXPECT_TRUE(tolerances.satisfies(value, -kLargest, kInfinity, own));
        EXPECT_TRUE(tolerances.satisfies(value, -kInfinity, kLargest, own));
        EXPECT_FALSE(tolerances.satisfies(value, kInfinity, kInfinity, own));
        EXPECT_FALSE(tolerances.satisfies(value, -kInfinity, -kInfinity, own));
        EXPECT_FALSE(tolerances.satisfies(value, kNan, kNan, own));
    }
}

TEST(ToleranceTest, Accepted)
{
    const Tolerances tolerances = defaults();
    std::mt19937_64 random(kSeed);
    std::vector<Real> bounds{0.0, kTiniest, 1e-6, -1e-6, 1.0, -1.0, std::nextafter(1.0, 2.0)};
    for (int draw = 0; draw < kDraws; ++draw)
    {
        bounds.push_back(drawn_bound(random));
    }
    for (const Real bound : bounds)
    {
        const Band cancelling{.absolute = std::abs(bound), .relative = 0.0};
        for (const Band own :
             {Band{}, drawn_band(random), cancelling, Band{0.0, 0.0}, Band{0.0, 1e-6}})
        {
            expect_edges(tolerances, bound, own);
        }
    }
}

TEST(ToleranceTest, AcceptedInfinity)
{
    const Tolerances tolerances = defaults();
    const Tolerances::Range free = tolerances.accepted(-kInfinity, kInfinity, Band{});
    EXPECT_EQ(free.lower, -kInfinity);
    EXPECT_EQ(free.upper, kInfinity);
    const Tolerances::Range empty = tolerances.accepted(kInfinity, -kInfinity, Band{});
    EXPECT_EQ(empty.lower, kInfinity);
    EXPECT_EQ(empty.upper, -kInfinity);
    for (const Band loose : {Band{kInfinity, 0.0}, Band{0.0, kInfinity}})
    {
        const Tolerances::Range entire = tolerances.accepted(0.0, 1.0, loose);
        EXPECT_EQ(entire.lower, -kInfinity);
        EXPECT_EQ(entire.upper, kInfinity);
    }
    EXPECT_EQ(tolerances.accepted(-kLargest, kLargest, Band{}).lower, -kInfinity);
    EXPECT_EQ(tolerances.accepted(-kLargest, kLargest, Band{}).upper, kInfinity);
}

TEST(ToleranceTest, Assured)
{
    const Tolerances tolerances = defaults();
    std::mt19937_64 random(kSeed);
    std::vector<Real> bounds{0.0, 1e-6, -1e-6, 1.0, -1.0, 1.0 + kEpsilon, 2.99999997, 60.0, 1e9};
    for (int draw = 0; draw < kDraws; ++draw)
    {
        bounds.push_back(drawn(random, -kModest, kModest));
        bounds.push_back(drawn(random, 0, 4));
    }
    for (const Real bound : bounds)
    {
        const Real size = std::abs(bound);
        for (const Band own : {modest_band(random),
                               Band{size, 0.0},
                               Band{0.0, 0.0},
                               Band{0.0, 1e-8},
                               Band{1e-6, 0.0},
                               Band{1e-6, 1e-8}})
        {
            expect_sides(tolerances, bound, own);
        }
    }
}

TEST(ToleranceTest, AssuredInfinity)
{
    const Tolerances tolerances = defaults();
    const Tolerances::Range free = tolerances.assured(-kInfinity, kInfinity, Band{});
    EXPECT_EQ(free.lower, -kInfinity);
    EXPECT_EQ(free.upper, kInfinity);
    const Tolerances::Range empty = tolerances.assured(kInfinity, -kInfinity, Band{});
    EXPECT_EQ(empty.lower, kInfinity);
    EXPECT_EQ(empty.upper, -kInfinity);
    const Tolerances::Range largest = tolerances.assured(-kLargest, kLargest, Band{});
    EXPECT_EQ(largest.lower, -kLargest);
    EXPECT_EQ(largest.upper, kLargest);
}

TEST(ToleranceTest, BarrierFloor)
{
    EXPECT_EQ(Tolerances::barrier_floor(0.0), std::numeric_limits<Real>::epsilon());
    EXPECT_EQ(Tolerances::barrier_floor(1.0), 0.1);
    EXPECT_LT(Tolerances::barrier_floor(1e-6), 1e-6);
    EXPECT_LT(Tolerances::barrier_floor(1e-20), 1e-20);
    EXPECT_GT(Tolerances::barrier_floor(1e-20), 0.0);
}

TEST(ToleranceTest, StepFloor)
{
    const Real epsilon = std::numeric_limits<Real>::epsilon();
    EXPECT_EQ(Tolerances::step_floor(0.0, 1.0), epsilon);
    EXPECT_EQ(Tolerances::step_floor(0.0, 0.5), 0.5 * epsilon);
    EXPECT_EQ(Tolerances::step_floor(1e-3, 1.0), 1e-3);
}

TEST(ToleranceTest, Unmoved)
{
    const std::array point{4.0, -2.0, 0.0, 5.0};
    EXPECT_EQ(Tolerances::unmoved(point, std::array{1.0, -1.0, 0.0, 0.0}), 2.0 * kEpsilon);
    EXPECT_EQ(Tolerances::unmoved(point, std::array{0.0, 0.0, 0.0, 0.5}), 10.0 * kEpsilon);
    EXPECT_EQ(Tolerances::unmoved(point, std::array{0.0, 0.0, 1.0, 1.0}), 0.0);
    EXPECT_EQ(Tolerances::unmoved(point, std::array{0.0, 0.0, 0.0, 0.0}), kInfinity);
}

TEST(ToleranceTest, GapFloor)
{
    EXPECT_EQ(Tolerances::gap_floor(1.0), kEpsilon);
    EXPECT_EQ(Tolerances::gap_floor(1e-8), kEpsilon * 1e-8);
    EXPECT_EQ(Tolerances::gap_floor(0.0), 0.0);
}

TEST(ToleranceTest, StationarityFloor)
{
    EXPECT_EQ(Tolerances::stationarity_floor(1.0), kEpsilon);
    EXPECT_EQ(Tolerances::stationarity_floor(1e3), kEpsilon * 1e3);
    EXPECT_EQ(Tolerances::stationarity_floor(kInfinity), 0.0);
    EXPECT_EQ(Tolerances::stationarity_floor(kNan), 0.0);
}

TEST(ToleranceTest, BoundMove)
{
    EXPECT_EQ(Tolerances::bound_move(0.0), 10.0 * kEpsilon);
    EXPECT_EQ(Tolerances::bound_move(0.5), 10.0 * kEpsilon);
    EXPECT_EQ(Tolerances::bound_move(-1e9), 10.0 * kEpsilon * 1e9);
    for (const Real bound : {0.0, 0.5, 1e9, -1e20, 1e300})
    {
        SCOPED_TRACE(bound);
        EXPECT_LT(bound - Tolerances::bound_move(bound), bound);
    }
}

TEST(ToleranceTest, PivotFloor)
{
    const Real infinity = std::numeric_limits<Real>::infinity();
    EXPECT_EQ(Tolerances::pivot_floor(1e-3, 1.0), 1e-3);
    EXPECT_EQ(Tolerances::pivot_floor(0.5, 0x1p40), 0x1p39);
    EXPECT_EQ(Tolerances::pivot_floor(1.0, kLargest), kLargest);
    EXPECT_EQ(Tolerances::pivot_floor(0.5, 0.0), 0.0);
    EXPECT_EQ(Tolerances::pivot_floor(0.0, 1.0), 0.0);
    EXPECT_EQ(Tolerances::pivot_floor(0.5, infinity), 0.0);
    EXPECT_EQ(Tolerances::pivot_floor(0.5, std::nan("")), 0.0);
}

TEST(ToleranceTest, Agree)
{
    const Real infinity = std::numeric_limits<Real>::infinity();
    for (const Real scale : {0x1p-900, 1.0, -1.0, 0x1p900})
    {
        SCOPED_TRACE(scale);
        EXPECT_TRUE(Tolerances::agree(scale, scale));
        EXPECT_TRUE(Tolerances::agree(scale, scale * (1.0 + 0x1p-26)));
        EXPECT_TRUE(Tolerances::agree(scale * (1.0 + 0x1p-26), scale));
        EXPECT_FALSE(Tolerances::agree(scale, scale * (1.0 + 0x1p-25)));
        EXPECT_FALSE(Tolerances::agree(scale * (1.0 + 0x1p-25), scale));
        EXPECT_FALSE(Tolerances::agree(scale, -scale));
        EXPECT_FALSE(Tolerances::agree(scale, 0.0));
        EXPECT_FALSE(Tolerances::agree(scale, infinity));
        EXPECT_FALSE(Tolerances::agree(scale, std::nan("")));
    }
    EXPECT_TRUE(Tolerances::agree(0.0, -0.0));
    EXPECT_FALSE(Tolerances::agree(infinity, infinity));
}

TEST(ToleranceTest, Refinable)
{
    EXPECT_TRUE(Tolerances::refinable(0.0));
    EXPECT_TRUE(Tolerances::refinable(1.0));
    EXPECT_TRUE(Tolerances::refinable(0x1p26));
    EXPECT_FALSE(Tolerances::refinable(std::nextafter(0x1p26, kInfinity)));
    EXPECT_FALSE(Tolerances::refinable(kInfinity));
    EXPECT_FALSE(Tolerances::refinable(kNan));
}

TEST(ToleranceTest, Settled)
{
    for (const Real magnitude : {0x1p-900, 1.0, 0x1p900})
    {
        SCOPED_TRACE(magnitude);
        const Real edge = 0x1p-26 * magnitude;
        EXPECT_TRUE(Tolerances::settled(0.0, magnitude));
        EXPECT_TRUE(Tolerances::settled(edge, magnitude));
        EXPECT_TRUE(Tolerances::settled(-edge, magnitude));
        EXPECT_FALSE(Tolerances::settled(std::nextafter(edge, kInfinity), magnitude));
        EXPECT_FALSE(Tolerances::settled(std::nextafter(-edge, -kInfinity), magnitude));
        EXPECT_FALSE(Tolerances::settled(kInfinity, magnitude));
        EXPECT_FALSE(Tolerances::settled(kNan, magnitude));
    }
    EXPECT_TRUE(Tolerances::settled(0.0, 0.0));
    EXPECT_FALSE(Tolerances::settled(kTiniest, 0.0));
    EXPECT_FALSE(Tolerances::settled(1.0, kInfinity));
    EXPECT_FALSE(Tolerances::settled(0.0, kNan));
}

TEST(ToleranceTest, Noise)
{
    EXPECT_EQ(defaults().noise(4.0), 4.0 * kEpsilon);
    EXPECT_EQ(defaults().noise(0.0), 0.0);
    EXPECT_EQ(defaults().noise(kInfinity), 0.0);
    EXPECT_EQ(defaults().noise(kNan), 0.0);
    Env env;
    Options options(env);
    options.set_double(Option::FdNoise, 0x1p-20);
    EXPECT_EQ(Tolerances(Lookup(options)).noise(3.0), 3.0 * 0x1p-20);
}

TEST(ToleranceTest, Compounded)
{
    for (Offset count = 1; count < Offset{1} << 51; count += count / 8 + 1)
    {
        const Real share = static_cast<Real>(count) * kRoundoff;
        const Real left = 1.0 - 2.0 * share;
        const Real factor = Tolerances::compounded(count);
        const Real below = std::nextafter(std::nextafter(factor, 0.0), 0.0);
        EXPECT_GT(std::fma(factor, left, -share), 0.0) << count;
        EXPECT_LT(std::fma(below, left, -share), 0.0) << count;
    }
}

TEST(ToleranceTest, CompoundedRange)
{
    EXPECT_GE(Tolerances::compounded(0), 0.0);
    EXPECT_LT(Tolerances::compounded((Offset{1} << 51) - 1), 0.5);
    EXPECT_EQ(Tolerances::compounded(Offset{1} << 51), kInfinity);
    EXPECT_EQ(Tolerances::compounded(biyos::kLargestOffset), kInfinity);
}

TEST(ToleranceTest, Rounding)
{
    EXPECT_GE(Tolerances::rounding(3.0, 0.0, 1000), 3.0 * Tolerances::compounded(1005));
    EXPECT_GE(Tolerances::rounding(1.0, 0.0, 1), 6.0 * kRoundoff);
    EXPECT_LT(Tolerances::rounding(1.0, 0.0, 1), 7.0 * kRoundoff);
}

TEST(ToleranceTest, RoundingUnderflow)
{
    EXPECT_GE(Tolerances::rounding(0.0, 0.0, 1), 6.0 * kTiniest);
    EXPECT_GE(Tolerances::rounding(0.0, 0.0, 1000), 1005.0 * kTiniest);
    EXPECT_GE(Tolerances::rounding(0.0, 0x1p900, 1), 0x1p900 * kTiniest);
    EXPECT_LE(Tolerances::rounding(0.0, 0x1p900, 1), 0x1p901 * kTiniest);
}

TEST(ToleranceTest, RoundingInfinite)
{
    for (const Real infinite : {kInfinity, kNan})
    {
        EXPECT_EQ(Tolerances::rounding(infinite, 0.0, 1), kInfinity);
        EXPECT_EQ(Tolerances::rounding(1.0, infinite, 1), kInfinity);
    }
    for (const Real magnitude : {0.0, 1.0})
    {
        EXPECT_EQ(Tolerances::rounding(magnitude, 0.0, Offset{1} << 51), kInfinity);
    }
}

TEST(ToleranceTest, Exceeds)
{
    EXPECT_TRUE(Tolerances::exceeds({.value = 1.0}, {.value = 0.5}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 0.5}, {.value = 0.5}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 0.5}, {.value = 1.0}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 1.0, .noise = 0.25}, {.value = 0.5, .noise = 0.25}));
    EXPECT_TRUE(Tolerances::exceeds({.value = 1.0, .noise = 0.25}, {.value = 0.5, .noise = 0.125}));
    EXPECT_TRUE(Tolerances::exceeds({.value = 1.0, .noise = 0.125}, {.value = 0.5, .noise = 0.25}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 1.0}, {.value = 0.5, .noise = 0.5}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 1.0, .noise = 0.5}, {.value = 0.5}));
}

TEST(ToleranceTest, SameRatio)
{
    EXPECT_TRUE(Tolerances::same_ratio(2.0, 2.0));
    EXPECT_TRUE(Tolerances::same_ratio(2.0 + 6.0 * kEpsilon, 2.0));
    EXPECT_TRUE(Tolerances::same_ratio(2.0 - 6.0 * kEpsilon, 2.0));
    EXPECT_FALSE(Tolerances::same_ratio(2.0 + 8.0 * kEpsilon, 2.0));
    EXPECT_FALSE(Tolerances::same_ratio(2.0 - 8.0 * kEpsilon, 2.0));
    EXPECT_TRUE(Tolerances::same_ratio(-0.5 - 1.5 * kEpsilon, -0.5));
    EXPECT_FALSE(Tolerances::same_ratio(-0.5 - 2.0 * kEpsilon, -0.5));
    EXPECT_FALSE(Tolerances::same_ratio(2.0, -2.0));
}

TEST(ToleranceTest, SameRatioNonfinite)
{
    const Real subnormal = std::numeric_limits<Real>::denorm_min();
    EXPECT_FALSE(Tolerances::same_ratio(0.0, 0.0));
    EXPECT_FALSE(Tolerances::same_ratio(subnormal, subnormal));
    EXPECT_FALSE(Tolerances::same_ratio(kInfinity, kInfinity));
    EXPECT_FALSE(Tolerances::same_ratio(kNan, 1.0));
    EXPECT_FALSE(Tolerances::same_ratio(1.0, kNan));
    EXPECT_FALSE(Tolerances::same_ratio(kInfinity, 1.0));
}

TEST(ToleranceTest, SameRatioRounded)
{
    for (const Real scale : {3.0, -0.1, 1.0 / 3.0, 1e10, -7e-9})
    {
        SCOPED_TRACE(scale);
        const Real first = 1.0 / 7.0;
        const Real reference = (scale * first) / first;
        for (int k = 1; k <= 64; ++k)
        {
            const Real coefficient = k / 7.0 + 1.0 / k;
            const Real ratio = (scale * coefficient) / coefficient;
            EXPECT_TRUE(Tolerances::same_ratio(ratio, reference));
        }
    }
}

TEST(ToleranceTest, ExceedsNonfinite)
{
    EXPECT_TRUE(Tolerances::exceeds({.value = kNan}, {.value = 0.0}));
    EXPECT_TRUE(Tolerances::exceeds({.value = 0.0}, {.value = kNan}));
    EXPECT_TRUE(Tolerances::exceeds({.value = 0.0, .noise = kNan}, {.value = 0.0}));
    EXPECT_TRUE(Tolerances::exceeds({.value = kInfinity}, {.value = kInfinity}));
    EXPECT_TRUE(Tolerances::exceeds({.value = kInfinity}, {.value = 1.0, .noise = 1e300}));
    EXPECT_FALSE(Tolerances::exceeds({.value = -kInfinity}, {.value = 1.0}));
    EXPECT_FALSE(Tolerances::exceeds({.value = 1.0}, {.value = kInfinity}));
    EXPECT_TRUE(Tolerances::exceeds({.value = kLargest}, {.value = -kLargest}));
    EXPECT_FALSE(Tolerances::exceeds({.value = -kLargest}, {.value = kLargest}));
}

TEST(ToleranceTest, Overflow)
{
    const Tolerances wide = tolerances_of(0.0, 1.5);
    EXPECT_FALSE(wide.approx_equal(kLargest, -kLargest));
    EXPECT_FALSE(wide.satisfies_lower(-kLargest, kLargest));
    EXPECT_FALSE(wide.satisfies_upper(kLargest, -kLargest));
    EXPECT_TRUE(wide.approx_equal(kLargest, kLargest / 4));

    const Tolerances wider = tolerances_of(0.0, 2.5);
    EXPECT_TRUE(wider.approx_equal(kLargest, -kLargest));
    EXPECT_TRUE(wider.satisfies_lower(-kLargest, kLargest));
    EXPECT_TRUE(wider.satisfies_upper(kLargest, -kLargest));

    const Tolerances loose = uniform(kInfinity);
    EXPECT_TRUE(loose.approx_equal(kLargest, -kLargest));
    EXPECT_TRUE(loose.satisfies_lower(-kLargest, kLargest));
}

TEST(ToleranceTest, Exact)
{
    const Tolerances tolerances = uniform(0.0);
    const Real above = std::nextafter(1.0, 2.0);
    EXPECT_TRUE(tolerances.is_zero(0.0));
    EXPECT_FALSE(tolerances.is_zero(std::numeric_limits<Real>::denorm_min()));
    EXPECT_TRUE(tolerances.approx_equal(1.0, 1.0));
    EXPECT_FALSE(tolerances.approx_equal(1.0, above));
    EXPECT_TRUE(tolerances.satisfies_lower(1.0, 1.0));
    EXPECT_FALSE(tolerances.satisfies_lower(1.0, above));
    EXPECT_TRUE(tolerances.satisfies_upper(1.0, 1.0));
    EXPECT_FALSE(tolerances.satisfies_upper(above, 1.0));
    EXPECT_TRUE(tolerances.is_integral(3.0));
    EXPECT_FALSE(tolerances.is_integral(std::nextafter(3.0, 4.0)));
}

TEST(ToleranceTest, Immutable)
{
    Env env;
    Options options(env);
    const Tolerances tolerances{Lookup(options)};
    options.set_double(Option::ZeroTol, 1.0);
    options.set_double(Option::FeasAbs, 1.0);
    options.set_double(Option::IntTol, 0.4);
    EXPECT_FALSE(tolerances.is_zero(0.5));
    EXPECT_FALSE(tolerances.approx_equal(0.0, 0.5));
    EXPECT_FALSE(tolerances.is_integral(0.25));
}

TEST(ToleranceTest, Model)
{
    Env env;
    Options options(env);
    Settings settings;
    settings.set_double(Option::ZeroTol, 1e-3, env.stream());
    settings.set_double(Option::IntTol, 0.0, env.stream());
    settings.set_double(Option::FeasAbs, 0.5, env.stream());
    settings.set_double(Option::FeasRel, 0.0, env.stream());
    const Tolerances model(Lookup(settings, options));
    const Tolerances shared{Lookup(options)};
    EXPECT_TRUE(model.is_zero(5e-4));
    EXPECT_FALSE(shared.is_zero(5e-4));
    EXPECT_FALSE(model.is_integral(1.0 + 1e-6));
    EXPECT_TRUE(shared.is_integral(1.0 + 1e-6));
    EXPECT_TRUE(model.satisfies_lower(1.6, 2.0));
    EXPECT_FALSE(shared.satisfies_lower(1.6, 2.0));
    EXPECT_TRUE(model.approx_equal(1e8, 1e8 + 0.25));
    EXPECT_TRUE(shared.approx_equal(1e8, 1e8 + 0.25));
    EXPECT_FALSE(model.approx_equal(1e8, 1e8 + 1.0));
    EXPECT_TRUE(shared.approx_equal(1e8, 1e8 + 1.0));
}

TEST(ToleranceTest, Threshold)
{
    Env env;
    Options options(env);
    options.set_double(Option::ScaleRuizTol, 0.25);
    const Tolerances tolerances{Lookup(options)};
    options.set_double(Option::ScaleRuizTol, 0.5);
    EXPECT_EQ(tolerances.threshold<Option::ScaleRuizTol>(), 0.25);
    EXPECT_EQ(defaults().threshold<Option::ScaleRuizTol>(), 1e-2);
    EXPECT_EQ(defaults().threshold<Option::PivotThresholdU>(), 1e-2);
    EXPECT_EQ(defaults().threshold<Option::PivotThresholdSmall>(), 100.0 * kEpsilon);
    EXPECT_EQ(defaults().threshold<Option::PivotQuasidefiniteDelta>(), 1e-8);
    EXPECT_EQ(defaults().threshold<Option::RefineTarget>(), std::numeric_limits<Real>::epsilon());
    static_assert(biyos::slot_of(Option::FeasAbs) == biyos::kThresholds.size());
}

TEST(ToleranceTest, Stopping)
{
    EXPECT_EQ(defaults().stationarity().absolute, 1e-3);
    EXPECT_EQ(defaults().stationarity().relative, 1e-6);
    EXPECT_EQ(defaults().complementarity().absolute, 1e-3);
    EXPECT_EQ(defaults().complementarity().relative, 1e-6);
    EXPECT_EQ(defaults().gap().absolute, kInfinity);
    EXPECT_EQ(defaults().gap().relative, 1e-8);
    Env env;
    Options options(env);
    options.set_double(Option::StatAbs, 0.25);
    options.set_double(Option::StatRel, 0.5);
    options.set_double(Option::ComplAbs, 2.0);
    options.set_double(Option::ComplRel, 4.0);
    options.set_double(Option::GapAbs, 16.0);
    options.set_double(Option::GapRel, 32.0);
    const Tolerances tolerances{Lookup(options)};
    options.set_double(Option::StatAbs, 8.0);
    EXPECT_EQ(tolerances.stationarity().absolute, 0.25);
    EXPECT_EQ(tolerances.stationarity().relative, 0.5);
    EXPECT_EQ(tolerances.complementarity().absolute, 2.0);
    EXPECT_EQ(tolerances.complementarity().relative, 4.0);
    EXPECT_EQ(tolerances.gap().absolute, 16.0);
    EXPECT_EQ(tolerances.gap().relative, 32.0);
}

TEST(ToleranceTest, GlobalBand)
{
    const Band band;
    EXPECT_TRUE(std::isnan(band.absolute));
    EXPECT_TRUE(std::isnan(band.relative));
}

TEST(ToleranceTest, OwnBand)
{
    const Tolerances tolerances = tolerances_of(1e-2, 1e-4);
    const Band global = tolerances.feasibility({});
    EXPECT_EQ(global.absolute, 1e-2);
    EXPECT_EQ(global.relative, 1e-4);
    const Band absolute = tolerances.feasibility({.absolute = 0.5});
    EXPECT_EQ(absolute.absolute, 0.5);
    EXPECT_EQ(absolute.relative, 1e-4);
    const Band relative = tolerances.feasibility({.relative = 0.0});
    EXPECT_EQ(relative.absolute, 1e-2);
    EXPECT_EQ(relative.relative, 0.0);
    const Band both = tolerances.feasibility({.absolute = 0.0, .relative = kInfinity});
    EXPECT_EQ(both.absolute, 0.0);
    EXPECT_EQ(both.relative, kInfinity);
}

TEST(ToleranceTest, OwnBounds)
{
    const Tolerances tolerances = defaults();
    EXPECT_FALSE(tolerances.satisfies_lower(-1e-3, 0.0));
    EXPECT_TRUE(tolerances.satisfies_lower(-1e-3, 0.0, {.absolute = 1e-2}));
    EXPECT_FALSE(tolerances.satisfies_lower(-2e-2, 0.0, {.absolute = 1e-2}));
    EXPECT_TRUE(tolerances.satisfies_upper(1e-3, 0.0, {.absolute = 1e-2}));
    EXPECT_FALSE(tolerances.satisfies_upper(2e-2, 0.0, {.absolute = 1e-2}));
    EXPECT_TRUE(tolerances.satisfies_lower(-5e-7, 0.0));
    EXPECT_FALSE(tolerances.satisfies_lower(-5e-7, 0.0, {.absolute = 0.0, .relative = 0.0}));
    EXPECT_FALSE(tolerances.satisfies_upper(5e-7, 0.0, {.absolute = 0.0, .relative = 0.0}));
    EXPECT_TRUE(tolerances.satisfies_lower(9.95, 10.0, {.relative = 1e-2}));
    EXPECT_FALSE(tolerances.satisfies_lower(9.85, 10.0, {.relative = 1e-2}));
    EXPECT_TRUE(tolerances.satisfies_upper(10.05, 10.0, {.relative = 1e-2}));
    EXPECT_FALSE(tolerances.satisfies_upper(10.15, 10.0, {.relative = 1e-2}));
    EXPECT_TRUE(tolerances.satisfies_lower(kInfinity, 0.0, {.absolute = 0.0}));
    EXPECT_FALSE(tolerances.satisfies_lower(-kInfinity, 0.0, {.absolute = kInfinity}));
    EXPECT_FALSE(tolerances.satisfies_lower(kNan, 0.0, {.absolute = kInfinity}));
}

TEST(ToleranceTest, Allowance)
{
    EXPECT_EQ(Tolerances::scale_of(0.5), 1.0);
    EXPECT_EQ(Tolerances::scale_of(-20.0), 20.0);
    EXPECT_EQ(Tolerances::scale_of(kInfinity), 1.0);
    EXPECT_EQ(Tolerances::scale_of(-kInfinity), 1.0);
    const Tolerances tolerances = tolerances_of(1e-2, 1e-4);
    EXPECT_EQ(tolerances.allowance(0.0, {}), 1e-2);
    EXPECT_EQ(tolerances.allowance(1e3, {}), 1e-1);
    EXPECT_EQ(tolerances.allowance(-kInfinity, {}), 1e-2);
    EXPECT_EQ(tolerances.allowance(1e3, {.absolute = 0.5}), 0.5);
    EXPECT_EQ(tolerances.allowance(1e3, {.relative = 0.0}), 1e-2);
    EXPECT_EQ(Tolerances::allowance_of(-1e3, {.absolute = 1e-6, .relative = 1e-4}), 1e-1);
    EXPECT_EQ(Tolerances::allowance_of(0.5, {.absolute = 1e-6, .relative = 1e-4}), 1e-4);
    EXPECT_EQ(Tolerances::allowance_of(kInfinity, {.absolute = 0.5, .relative = 1e-4}), 0.5);
}

TEST(ToleranceTest, Weight)
{
    const Real epsilon = std::numeric_limits<Real>::epsilon();
    const Tolerances tolerances = tolerances_of(1e-2, 1e-4);
    EXPECT_EQ(tolerances.weight(1e3, {}), 1e-1);
    EXPECT_EQ(tolerances.weight(1e3, {.absolute = 0.0, .relative = 0.0}), epsilon);
    EXPECT_EQ(tolerances_of(0.0, 0.0).weight(0.0, {}), epsilon);
    EXPECT_EQ(tolerances_of(0.0, 0.0).weight(-kInfinity, {}), epsilon);
}

TEST(ToleranceTest, ViolationUnit)
{
    EXPECT_EQ(Tolerances::violation_unit(std::array{0.5, 0.25}), 6.0);
    EXPECT_EQ(Tolerances::violation_unit(std::array{4.0}), 0.25);
    EXPECT_EQ(Tolerances::violation_unit({}), 1.0);
}

TEST(ToleranceTest, ViolationScale)
{
    EXPECT_EQ(Tolerances::violation_scale(std::array{0.5, 0.25}), 2.0 / 6.0);
    EXPECT_EQ(Tolerances::violation_scale(std::array{4.0}), 4.0);
    EXPECT_EQ(Tolerances::violation_scale({}), 1.0);
}

TEST(ToleranceTest, GlobalOwn)
{
    const std::array grid{-1e9, -1.0, -1e-6, -5e-7, 0.0, 5e-7, 1e-6, 1.0, 1e9 - 500.0, 1e9};
    for (const Tolerances &tolerances : {defaults(), tolerances_of(0.0, 0.5), uniform(0.1)})
    {
        for (const Real x : grid)
        {
            for (const Real bound : grid)
            {
                EXPECT_EQ(tolerances.satisfies_lower(x, bound, {}),
                          tolerances.satisfies_lower(x, bound));
                EXPECT_EQ(tolerances.satisfies_upper(x, bound, {}),
                          tolerances.satisfies_upper(x, bound));
            }
        }
    }
}
