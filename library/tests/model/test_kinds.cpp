#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "random.hpp"
#include "tolerances.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace
{

using biyos::Band;
using biyos::Box;
using biyos::Choices;
using biyos::choices_of;
using biyos::clamped;
using biyos::Env;
using biyos::Fork;
using biyos::fork_of;
using biyos::hull;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::levels_of;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::widest;
using biyos::test::Engine;
using biyos::test::pick;
using biyos::test::tolerances_of;
using biyos::test::unit;

constexpr Real kIntTol = 1e-5;
constexpr Real kFeasTol = 1e-6;
constexpr Real kDense = 9007199254740992.0;
constexpr Real kLargestExponent = 15.0;
constexpr int kDraws = 5000;
constexpr Offset kDigits = 54;
constexpr int kWidest = 40;
constexpr std::uint64_t kSeed = 20261223;

Real between(Engine &random, Real lowest, Real highest)
{
    return lowest + (highest - lowest) * unit(random);
}

Real power_of_ten(Engine &random, Real lowest, Real highest)
{
    return std::pow(10.0, between(random, lowest, highest));
}

Band drawn_band(Engine &random)
{
    const std::size_t choice = pick(random, 4);
    if (choice == 0)
    {
        return Band{};
    }
    if (choice == 1)
    {
        return {.absolute = 0.0, .relative = 0.0};
    }
    const Real relative = power_of_ten(random, -9.0, -3.0);
    if (choice == 2)
    {
        return {.absolute = std::numeric_limits<Real>::quiet_NaN(), .relative = relative};
    }
    return {.absolute = power_of_ten(random, -9.0, -3.0), .relative = relative};
}

Real near(Engine &random, Real integer)
{
    if (pick(random, 10) == 0)
    {
        return integer;
    }
    const Real scale = power_of_ten(random, -9.0, -2.0) * (std::max)(1.0, std::abs(integer));
    return integer + scale * between(random, -1.0, 1.0);
}

Real drawn_integer(Engine &random, VariableKind kind)
{
    if (kind == VariableKind::Binary)
    {
        return static_cast<Real>(pick(random, 4)) - 1.0;
    }
    const Real magnitude = power_of_ten(random, 0.0, kLargestExponent);
    return std::round(magnitude * between(random, -1.0, 1.0));
}

Box drawn_bounds(Engine &random, VariableKind kind)
{
    const Real first = drawn_integer(random, kind);
    const Real width = static_cast<Real>(pick(random, 5)) - 1.0;
    const bool free_lower = pick(random, 10) == 0;
    const bool free_upper = pick(random, 10) == 0;
    return {.lower = free_lower ? -kInfinity : near(random, first),
            .upper = free_upper ? kInfinity : near(random, first + width)};
}

Box clipped(VariableKind kind, Box bounds)
{
    const Variable range = widest(kind);
    return {.lower = (std::max)(bounds.lower, range.lower),
            .upper = (std::min)(bounds.upper, range.upper)};
}

void expect_inside(const std::optional<Box> &box, Box bounds)
{
    const Real first = std::ceil(bounds.lower);
    const Real last = std::floor(bounds.upper);
    if (first > last)
    {
        return;
    }
    ASSERT_TRUE(box.has_value());
    EXPECT_LE(box->lower, first);
    EXPECT_GE(box->upper, last);
}

void expect_sides(const std::optional<Box> &box, Box bounds, Band own, const Tolerances &tolerances)
{
    if (!box)
    {
        return;
    }
    EXPECT_LE(box->lower, box->upper);
    if (std::isfinite(box->lower))
    {
        EXPECT_TRUE(identical(std::round(box->lower), box->lower));
        EXPECT_TRUE(tolerances.satisfies_lower(box->lower, bounds.lower, own));
    }
    if (std::isfinite(box->upper))
    {
        EXPECT_TRUE(identical(std::round(box->upper), box->upper));
        EXPECT_TRUE(tolerances.satisfies_upper(box->upper, bounds.upper, own));
    }
}

void expect_nearest(const std::optional<Box> &box,
                    Box bounds,
                    Band own,
                    const Tolerances &tolerances)
{
    if (!box)
    {
        return;
    }
    const Real lower = std::round(bounds.lower) + 0.0;
    if (std::isfinite(lower) && tolerances.satisfies_lower(lower, bounds.lower, own))
    {
        EXPECT_TRUE(identical(box->lower, lower));
    }
    const Real upper = std::round(bounds.upper) + 0.0;
    if (std::isfinite(upper) && tolerances.satisfies_upper(upper, bounds.upper, own))
    {
        EXPECT_TRUE(identical(box->upper, upper));
    }
}

void expect_empty(const std::optional<Box> &box, Box bounds, Band own, const Tolerances &tolerances)
{
    if (box || bounds.lower > bounds.upper)
    {
        return;
    }
    for (const Real value : {std::round(bounds.lower), std::round(bounds.upper)})
    {
        EXPECT_FALSE(tolerances.satisfies_lower(value, bounds.lower, own) &&
                     tolerances.satisfies_upper(value, bounds.upper, own));
    }
}

class KindTest : public testing::Test
{
  protected:
    KindTest() : options_(env_), tolerances_(Lookup(options_)) {}

    std::optional<Box> integer(Real lower, Real upper) const
    {
        return hull(VariableKind::Integer, lower, upper, Band{}, tolerances_);
    }

    bool holds(VariableKind kind, Real value) const
    {
        return biyos::holds(kind, value, tolerances_);
    }

    std::optional<Real> integer_of(VariableKind kind, Real value) const
    {
        return biyos::integer_of(kind, value, tolerances_);
    }

    static void expect_fork(Box box, std::optional<Real> value, const Fork &expected)
    {
        const std::optional<Fork> fork = fork_of(VariableKind::Integer, box, value);
        ASSERT_TRUE(fork.has_value());
        EXPECT_TRUE(identical(fork->below, expected.below));
        EXPECT_TRUE(identical(fork->above, expected.above));
    }

    static bool splits(VariableKind kind, Box box, std::optional<Real> value)
    {
        return fork_of(kind, box, value).has_value();
    }

    static void expect_halves(Real lower, Real upper, const Fork &expected)
    {
        expect_fork({.lower = lower, .upper = upper}, std::nullopt, expected);
    }

    static Offset halvings(Real lower, Real upper)
    {
        const std::optional<Fork> fork =
            fork_of(VariableKind::Integer, {.lower = lower, .upper = upper}, std::nullopt);
        if (!fork)
        {
            return 0;
        }
        return 1 + (std::max)(halvings(lower, fork->below), halvings(fork->above, upper));
    }

    static void expect_choices(Choices choices, Offset open, Offset levels)
    {
        EXPECT_EQ(choices.open, open);
        EXPECT_EQ(choices.levels, levels);
    }

    Env env_;
    Options options_;
    Tolerances tolerances_;
};

}

TEST_F(KindTest, Rounds)
{
    const std::optional<Box> box = integer(0.2, 3.9);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 1.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
}

TEST_F(KindTest, WithinTolerance)
{
    const std::optional<Box> box = integer(2.0 - kFeasTol / 2.0, 3.0 + kFeasTol / 2.0);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 2.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
    const std::optional<Box> inner = integer(2.0 + kFeasTol / 2.0, 3.0 - kFeasTol / 2.0);
    ASSERT_TRUE(inner.has_value());
    EXPECT_TRUE(identical(inner->lower, 2.0));
    EXPECT_TRUE(identical(inner->upper, 3.0));
}

TEST_F(KindTest, Outside)
{
    const std::optional<Box> box = integer(2.0 + 2.0 * kIntTol, 4.0 - 2.0 * kIntTol);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, 3.0));
    EXPECT_TRUE(identical(box->upper, 3.0));
    EXPECT_FALSE(integer(2.0 + 2.0 * kIntTol, 3.0 - 2.0 * kIntTol).has_value());
}

TEST_F(KindTest, Crossing)
{
    const std::optional<Box> above = integer(2.0 + kIntTol / 2.0, 5.0);
    ASSERT_TRUE(above.has_value());
    EXPECT_TRUE(identical(above->lower, 3.0));
    EXPECT_TRUE(identical(above->upper, 5.0));
    const std::optional<Box> below = integer(0.0, 2.0 - kIntTol / 2.0);
    ASSERT_TRUE(below.has_value());
    EXPECT_TRUE(identical(below->lower, 0.0));
    EXPECT_TRUE(identical(below->upper, 1.0));
}

TEST_F(KindTest, Nearest)
{
    const Real large = 1e9 + 400.0;
    const std::optional<Box> exact = integer(large, large + 2.0);
    ASSERT_TRUE(exact.has_value());
    EXPECT_TRUE(identical(exact->lower, large));
    EXPECT_TRUE(identical(exact->upper, large + 2.0));
    const std::optional<Box> above = integer(large + 0.3, large + 1.7);
    ASSERT_TRUE(above.has_value());
    EXPECT_TRUE(identical(above->lower, large));
    EXPECT_TRUE(identical(above->upper, large + 2.0));
    const std::optional<Box> inner = integer(large + 0.7, large + 1.3);
    ASSERT_TRUE(inner.has_value());
    EXPECT_TRUE(identical(inner->lower, large + 1.0));
    EXPECT_TRUE(identical(inner->upper, large + 1.0));
}

TEST_F(KindTest, OwnBand)
{
    const Real lower = 2.0 + kIntTol / 2.0;
    const Band loose{.absolute = kIntTol, .relative = 0.0};
    const std::optional<Box> wide = hull(VariableKind::Integer, lower, 5.0, loose, tolerances_);
    ASSERT_TRUE(wide.has_value());
    EXPECT_TRUE(identical(wide->lower, 2.0));
    const Band exact{.absolute = 0.0, .relative = 0.0};
    const std::optional<Box> tight =
        hull(VariableKind::Integer, 2.0 + kFeasTol / 2.0, 5.0, exact, tolerances_);
    ASSERT_TRUE(tight.has_value());
    EXPECT_TRUE(identical(tight->lower, 3.0));
}

TEST_F(KindTest, Accepted)
{
    Engine random(kSeed);
    const Tolerances exact = tolerances_of(0.0, 0.0);
    const std::array<const Tolerances *, 2> both{&tolerances_, &exact};
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const VariableKind kind =
            pick(random, 4) == 0 ? VariableKind::Binary : VariableKind::Integer;
        const Box drawn = drawn_bounds(random, kind);
        const Box bounds = clipped(kind, drawn);
        const Band own = drawn_band(random);
        for (const Tolerances *tolerances : both)
        {
            const std::optional<Box> box = hull(kind, drawn.lower, drawn.upper, own, *tolerances);
            SCOPED_TRACE(testing::Message() << std::hexfloat << drawn.lower << " " << drawn.upper
                                            << " " << own.absolute << " " << own.relative);
            expect_inside(box, bounds);
            expect_sides(box, bounds, own, *tolerances);
            expect_nearest(box, bounds, own, *tolerances);
            expect_empty(box, bounds, own, *tolerances);
        }
    }
}

TEST_F(KindTest, Empty)
{
    EXPECT_FALSE(integer(0.3, 0.7).has_value());
}

TEST_F(KindTest, Infinite)
{
    const std::optional<Box> box = integer(-kInfinity, kInfinity);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, -kInfinity));
    EXPECT_TRUE(identical(box->upper, kInfinity));
}

TEST_F(KindTest, Binary)
{
    const std::optional<Box> wide = hull(VariableKind::Binary, -2.5, 5.5, Band{}, tolerances_);
    ASSERT_TRUE(wide.has_value());
    EXPECT_TRUE(identical(wide->lower, 0.0));
    EXPECT_TRUE(identical(wide->upper, 1.0));
    const std::optional<Box> free =
        hull(VariableKind::Binary, -kInfinity, kInfinity, Band{}, tolerances_);
    ASSERT_TRUE(free.has_value());
    EXPECT_TRUE(identical(free->lower, 0.0));
    EXPECT_TRUE(identical(free->upper, 1.0));
    EXPECT_FALSE(hull(VariableKind::Binary, 1.5, 2.0, Band{}, tolerances_).has_value());
}

TEST_F(KindTest, NegativeZero)
{
    const std::optional<Box> box = integer(-0.3, 0.2);
    ASSERT_TRUE(box.has_value());
    EXPECT_TRUE(identical(box->lower, box->upper));
    EXPECT_TRUE(identical(box->lower, 0.0));
    const std::optional<Box> signed_zero = integer(-0.0, -0.0);
    ASSERT_TRUE(signed_zero.has_value());
    EXPECT_TRUE(identical(signed_zero->lower, signed_zero->upper));
    const std::optional<Box> binary = hull(VariableKind::Binary, -0.3, 0.2, Band{}, tolerances_);
    ASSERT_TRUE(binary.has_value());
    EXPECT_TRUE(identical(binary->lower, binary->upper));
}

TEST_F(KindTest, Unchanged)
{
    for (const VariableKind kind :
         {VariableKind::Continuous, VariableKind::SemiContinuous, VariableKind::SemiInteger})
    {
        const std::optional<Box> box = hull(kind, 0.3, 0.7, Band{}, tolerances_);
        ASSERT_TRUE(box.has_value());
        EXPECT_TRUE(identical(box->lower, 0.3));
        EXPECT_TRUE(identical(box->upper, 0.7));
    }
}

TEST_F(KindTest, Holds)
{
    EXPECT_TRUE(holds(VariableKind::Continuous, 0.3));
    EXPECT_TRUE(holds(VariableKind::Integer, 2.0 + kIntTol / 2.0));
    EXPECT_TRUE(holds(VariableKind::Integer, -7.0));
    EXPECT_FALSE(holds(VariableKind::Integer, 2.5));
    EXPECT_FALSE(holds(VariableKind::Integer, 2.0 + 2.0 * kIntTol));
    EXPECT_TRUE(holds(VariableKind::Binary, 0.0));
    EXPECT_TRUE(holds(VariableKind::Binary, 1.0 - kIntTol / 2.0));
    EXPECT_FALSE(holds(VariableKind::Binary, 2.0));
    EXPECT_FALSE(holds(VariableKind::Binary, -1.0));
    EXPECT_FALSE(holds(VariableKind::Binary, 0.5));
    EXPECT_FALSE(holds(VariableKind::SemiContinuous, 0.0));
    EXPECT_FALSE(holds(VariableKind::SemiInteger, 0.0));
}

TEST_F(KindTest, Clamped)
{
    const Box box{.lower = -1.0, .upper = 2.0};
    EXPECT_TRUE(identical(clamped(-3.0, box), -1.0));
    EXPECT_TRUE(identical(clamped(0.5, box), 0.5));
    EXPECT_TRUE(identical(clamped(kInfinity, box), 2.0));
}

TEST_F(KindTest, Integer)
{
    const std::optional<Real> close = integer_of(VariableKind::Integer, 2.0 + 0.9 * kIntTol);
    ASSERT_TRUE(close.has_value());
    EXPECT_TRUE(identical(*close, 2.0));
    const std::optional<Real> zero = integer_of(VariableKind::Integer, -1e-12);
    ASSERT_TRUE(zero.has_value());
    EXPECT_TRUE(identical(*zero, 0.0));
    const std::optional<Real> one = integer_of(VariableKind::Binary, 1.0 - kIntTol / 2.0);
    ASSERT_TRUE(one.has_value());
    EXPECT_TRUE(identical(*one, 1.0));
    const std::optional<Real> kept = integer_of(VariableKind::Integer, kDense + 2.0);
    ASSERT_TRUE(kept.has_value());
    EXPECT_TRUE(identical(*kept, kDense + 2.0));
    EXPECT_FALSE(integer_of(VariableKind::Integer, 2.5));
    EXPECT_FALSE(integer_of(VariableKind::Integer, kInfinity));
    EXPECT_FALSE(integer_of(VariableKind::Integer, std::nan("")));
    EXPECT_FALSE(integer_of(VariableKind::Binary, 2.0));
    EXPECT_FALSE(integer_of(VariableKind::Continuous, 1.0));
    EXPECT_FALSE(integer_of(VariableKind::SemiInteger, 1.0));
}

TEST_F(KindTest, Discrete)
{
    EXPECT_FALSE(biyos::discrete(VariableKind::Continuous));
    Model model;
    EXPECT_FALSE(biyos::discrete(model));
    const biyos::Variable plain{.kind = VariableKind::Continuous, .lower = 0.0, .upper = 1.0};
    model.add_variables(std::array{plain, plain});
    EXPECT_FALSE(biyos::discrete(model));
    for (const VariableKind kind : {VariableKind::Binary,
                                    VariableKind::Integer,
                                    VariableKind::SemiContinuous,
                                    VariableKind::SemiInteger})
    {
        EXPECT_TRUE(biyos::discrete(kind));
        const biyos::Variable last{.kind = kind, .lower = 0.0, .upper = 1.0};
        model.set_variables(std::array<biyos::Index, 1>{1}, std::array{last});
        EXPECT_TRUE(biyos::discrete(model));
    }
}

TEST_F(KindTest, Fork)
{
    expect_fork({.lower = 0.0, .upper = 4.0}, 2.4, {.below = 2.0, .above = 3.0});
    expect_fork({.lower = -2.0, .upper = 2.0}, -0.4, {.below = -1.0, .above = 0.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, 2.0, {.below = 2.0, .above = 3.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, 2.0 + kIntTol / 2.0, {.below = 2.0, .above = 3.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, 2.0 - kIntTol / 2.0, {.below = 1.0, .above = 2.0});
    expect_fork({.lower = -kInfinity, .upper = 5.0}, -7.5, {.below = -8.0, .above = -7.0});
    expect_fork({.lower = 0.0, .upper = kInfinity}, 7.5, {.below = 7.0, .above = 8.0});
    const std::optional<Fork> binary =
        fork_of(VariableKind::Binary, {.lower = 0.0, .upper = 1.0}, 1.0);
    ASSERT_TRUE(binary.has_value());
    EXPECT_TRUE(identical(binary->below, 0.0));
    EXPECT_TRUE(identical(binary->above, 1.0));
}

TEST_F(KindTest, Sides)
{
    expect_fork({.lower = 0.0, .upper = 4.0}, 4.0, {.below = 3.0, .above = 4.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, 0.0, {.below = 0.0, .above = 1.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, 7.5, {.below = 3.0, .above = 4.0});
    expect_fork({.lower = 1.0, .upper = 4.0}, -3.0, {.below = 1.0, .above = 2.0});
    expect_fork({.lower = 0.0, .upper = 4.0}, -0.0, {.below = 0.0, .above = 1.0});
    expect_fork({.lower = -1.0, .upper = 0.0}, -0.0, {.below = -1.0, .above = 0.0});
}

TEST_F(KindTest, Halves)
{
    expect_halves(0.0, 1.0, {.below = 0.0, .above = 1.0});
    expect_halves(0.0, 4.0, {.below = 2.0, .above = 3.0});
    expect_halves(-3.0, 10.0, {.below = 3.0, .above = 4.0});
    expect_halves(-2.0, -1.0, {.below = -2.0, .above = -1.0});
    const std::optional<Fork> binary =
        fork_of(VariableKind::Binary, {.lower = 0.0, .upper = 1.0}, std::nullopt);
    ASSERT_TRUE(binary.has_value());
    EXPECT_TRUE(identical(binary->below, 0.0));
    EXPECT_TRUE(identical(binary->above, 1.0));
}

TEST_F(KindTest, DenseHalves)
{
    const Real half = kDense / 2.0;
    expect_halves(0.0, kDense, {.below = half, .above = half + 1.0});
    expect_halves(half, half + 1.0, {.below = half, .above = half + 1.0});
    expect_halves(0.0, 4.0 * kDense, {.below = 2.0 * kDense, .above = 2.0 * kDense + 4.0});
    expect_halves(kDense, kDense + 2.0, {.below = kDense, .above = kDense + 2.0});
    expect_halves(kDense + 2.0, kDense + 4.0, {.below = kDense + 2.0, .above = kDense + 4.0});
    expect_halves(-2.0 * kDense,
                  -2.0 * kDense + 2.0,
                  {.below = -2.0 * kDense, .above = -2.0 * kDense + 2.0});
}

TEST_F(KindTest, LargestHalves)
{
    const Real unit = std::ldexp(1.0, 1021);
    const Real middle = 5.0 * unit;
    const Real next = std::nextafter(middle, kInfinity);
    expect_halves(4.0 * unit, 6.0 * unit, {.below = middle, .above = next});
}

TEST_F(KindTest, DenseSides)
{
    const Real wide = 4.0 * kDense;
    expect_fork({.lower = wide, .upper = wide + 8.0},
                wide + 8.0,
                {.below = wide, .above = wide + 8.0});
    expect_fork({.lower = wide, .upper = wide + 16.0}, wide, {.below = wide, .above = wide + 8.0});
    expect_fork({.lower = -wide - 8.0, .upper = -wide},
                -wide,
                {.below = -wide - 8.0, .above = -wide});
}

TEST_F(KindTest, Whole)
{
    const Real largest = (std::numeric_limits<Real>::max)();
    EXPECT_FALSE(splits(VariableKind::Integer, {.lower = 2.0, .upper = 2.0}, 2.0));
    EXPECT_FALSE(splits(VariableKind::Integer, {.lower = 2.0, .upper = 2.0}, std::nullopt));
    EXPECT_FALSE(splits(VariableKind::Integer, {.lower = 0.0, .upper = kInfinity}, std::nullopt));
    EXPECT_FALSE(splits(VariableKind::Integer, {.lower = -kInfinity, .upper = 0.0}, std::nullopt));
    EXPECT_FALSE(splits(VariableKind::Integer, {.lower = largest, .upper = kInfinity}, largest));
    for (const VariableKind kind :
         {VariableKind::Continuous, VariableKind::SemiContinuous, VariableKind::SemiInteger})
    {
        EXPECT_FALSE(splits(kind, {.lower = 0.0, .upper = 4.0}, 0.5));
        EXPECT_FALSE(splits(kind, {.lower = 0.0, .upper = 4.0}, std::nullopt));
    }
}

TEST_F(KindTest, Levels)
{
    const Box unit{.lower = 0.0, .upper = 1.0};
    const Box fixed{.lower = 1.0, .upper = 1.0};
    const Box wide{.lower = -3.0, .upper = 5.0};
    EXPECT_EQ(levels_of(VariableKind::Continuous, wide), 0);
    EXPECT_EQ(levels_of(VariableKind::Binary, unit), 1);
    EXPECT_EQ(levels_of(VariableKind::Binary, fixed), 0);
    EXPECT_EQ(levels_of(VariableKind::Integer, wide), 4);
    EXPECT_EQ(levels_of(VariableKind::Integer, fixed), 0);
    EXPECT_EQ(levels_of(VariableKind::SemiContinuous, wide), 1);
    EXPECT_EQ(levels_of(VariableKind::SemiInteger, wide), 5);
}

TEST_F(KindTest, Halvings)
{
    for (int width = 0; width <= kWidest; ++width)
    {
        const Box box{.lower = -7.0, .upper = static_cast<Real>(width) - 7.0};
        EXPECT_EQ(levels_of(VariableKind::Integer, box), halvings(box.lower, box.upper)) << width;
    }
}

TEST_F(KindTest, EndlessLevels)
{
    for (const Box &box : {Box{.lower = 0.0, .upper = kDense},
                           Box{.lower = 0.0, .upper = kInfinity},
                           Box{.lower = -kInfinity, .upper = 0.0},
                           Box{.lower = 2.0 * kDense, .upper = kInfinity},
                           Box{.lower = -kInfinity, .upper = kInfinity}})
    {
        EXPECT_EQ(levels_of(VariableKind::Integer, box), kDigits);
    }
}

TEST_F(KindTest, Choices)
{
    Model model;
    const std::array lower{0.0, 0.0, 0.0, 3.0};
    const std::array upper{9.0, 1.0, 9.0, 3.0};
    expect_choices(choices_of(model, lower, upper), 0, 0);
    model.add_variables(std::array{widest(VariableKind::Continuous),
                                   widest(VariableKind::Binary),
                                   widest(VariableKind::Integer),
                                   widest(VariableKind::Integer)});
    expect_choices(choices_of(model, lower, upper), 2, 5);
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    model.add_indicators(std::array{
        biyos::Indicator{.variable = 1, .value = 1, .function = 0, .lower = 0.0, .upper = 1.0}});
    expect_choices(choices_of(model, lower, upper), 3, 6);
    model.add_complements(std::array{
        biyos::Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 0}});
    expect_choices(choices_of(model, lower, upper), 4, 7);
    const std::array members{biyos::Member{.variable = 0, .weight = 1.0},
                             biyos::Member{.variable = 1, .weight = 2.0},
                             biyos::Member{.variable = 2, .weight = 3.0}};
    model.add_special_ordered_sets(std::array{biyos::SpecialOrderedSetKind::One},
                                   std::array<Offset, 2>{0, 3},
                                   members);
    expect_choices(choices_of(model, lower, upper), 5, 9);
}
