#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "formula.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/enclosures.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace
{

using biyos::Index;
using biyos::Interval;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::solver::nlp::Enclosed;
using biyos::solver::nlp::Enclosures;
using biyos::solver::nlp::Part;
using biyos::test::affine;
using biyos::test::continuous;
using biyos::test::formula_model;
using biyos::test::Nodes;
using biyos::test::power;
using biyos::test::unary;

constexpr Real kSlack = 1024.0 * kEpsilon;
constexpr Real kLarge = 1e16;
constexpr Real kHuge = 1e200;
constexpr Real kNotNumber = std::numeric_limits<Real>::quiet_NaN();
constexpr std::array kWhole{Part{.function = 0, .weight = 1.0, .side = 0.0}};

Offset exponential(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_EXP, x[0]);
}

Offset root(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_SQRT, x[0]);
}

Offset cancelled(Model &model, Nodes x)
{
    return power(model, affine(model, 0.3, {x[0], x[1]}, {-0.1, -0.2}), 1.5);
}

Offset cubic(Model &model, Nodes x)
{
    return power(model, x[0], 3.0);
}

Model mixed()
{
    const auto free = continuous(-kInfinity, kInfinity);
    Model model = formula_model({continuous(0.0, 2.0), free, free}, {exponential});
    model.add_linear_terms(std::array<Index, 1>{0},
                           std::array<Offset, 2>{0, 1},
                           {{.variable = 0, .coefficient = 3.0}});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 1, .column = 1, .coefficient = 0.7}, {.row = 0, .column = 1, .coefficient = 1.1}});
    return model;
}

class Fixture
{
  public:
    explicit Fixture(Model built) : model_(std::move(built)), enclosures_(model_, tolerances_) {}

    void place(std::span<const Real> lower, std::span<const Real> upper, std::span<const Real> x)
    {
        enclosures_.place({.lower = lower, .upper = upper, .own = {}}, x);
    }

    std::optional<Enclosed> of(std::span<const Part> parts) { return enclosures_.of(parts); }

  private:
    biyos::Env env_;
    biyos::Tolerances tolerances_{biyos::Lookup(env_.options())};
    Model model_;
    Enclosures enclosures_;
};

void expect_around(Interval found, Real expected)
{
    const Real slack = kSlack * std::abs(expected);
    EXPECT_LE(found.lower(), expected);
    EXPECT_GE(found.upper(), expected);
    EXPECT_GE(found.lower(), expected - slack);
    EXPECT_LE(found.upper(), expected + slack);
}

bool encloses(Fixture &fixture, Real lower, Real upper, Real x)
{
    fixture.place(std::array{lower}, std::array{upper}, std::array{x});
    return fixture.of(kWhole).has_value();
}

TEST(EnclosuresTest, Terms)
{
    Fixture fixture(mixed());
    const std::array lower{0.0, -kInfinity, -kInfinity};
    const std::array upper{2.0, kInfinity, kInfinity};
    const std::array x{0.5, 2.0, 1.0};
    fixture.place(lower, upper, x);
    const Real raised = std::exp(0.5);
    const Real value = -2.0 * (raised + 1.5 + 0.7 * 4.0 + 1.1 - 0.25);
    for (int turn = 0; turn < 2; ++turn)
    {
        const std::optional<Enclosed> found =
            fixture.of(std::array{Part{.function = 0, .weight = -2.0, .side = 0.25}});
        ASSERT_TRUE(found);
        EXPECT_LE(found->least, value);
        EXPECT_GE(found->least, value - kSlack * std::abs(value));
        expect_around(found->slopes[0], -2.0 * (raised + 3.0 + 1.1 * 2.0));
        expect_around(found->slopes[1], -2.0 * (2.0 * 0.7 * 2.0 + 1.1 * 0.5));
        EXPECT_TRUE(is_zero_point(found->slopes[2]));
    }
}

TEST(EnclosuresTest, Margin)
{
    Model model = formula_model({continuous(0.0, 1.0)}, {exponential});
    model.set_constants(std::array<Index, 1>{0}, std::array{kLarge});
    Fixture fixture(std::move(model));
    fixture.place(std::array{0.0}, std::array{1.0}, std::array{0.0});
    const std::optional<Enclosed> found =
        fixture.of(std::array{Part{.function = 0, .weight = 1.0, .side = kLarge}});
    ASSERT_TRUE(found);
    EXPECT_LE(found->least, 1.0);
    EXPECT_GE(found->least, 1.0 - kSlack);
}

TEST(EnclosuresTest, Shared)
{
    Fixture fixture(formula_model({continuous(0.0, 1.0)}, {exponential, cubic}));
    fixture.place(std::array{0.0}, std::array{1.0}, std::array{0.5});
    const std::array parts{Part{.function = 0, .weight = 2.0, .side = 0.0},
                           Part{.function = 1, .weight = 3.0, .side = 1.0}};
    const std::optional<Enclosed> found = fixture.of(parts);
    ASSERT_TRUE(found);
    EXPECT_LE(found->least, 2.0 * std::exp(0.5) - 3.0 * 0.875);
    expect_around(found->slopes[0], 2.0 * std::exp(0.5) + 9.0 * 0.25);
}

TEST(EnclosuresTest, Steep)
{
    Fixture fixture(formula_model({continuous(0.0, 1.0)}, {root}));
    EXPECT_FALSE(encloses(fixture, 0.0, 1.0, 0.0));
    EXPECT_TRUE(encloses(fixture, 0.0, 1.0, 0.25));
}

TEST(EnclosuresTest, Pinned)
{
    Fixture fixture(formula_model({continuous(0.0, 1.0)}, {root}));
    fixture.place(std::array{0.0}, std::array{0.0}, std::array{0.0});
    const std::optional<Enclosed> found = fixture.of(kWhole);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->least, 0.0);
    EXPECT_TRUE(is_zero_point(found->slopes[0]));
}

TEST(EnclosuresTest, Undefined)
{
    const auto unit = continuous(0.0, 1.0);
    Fixture fixture(formula_model({unit, unit}, {cancelled}));
    const std::array lower{0.0, 0.0};
    const std::array upper{1.0, 1.0};
    fixture.place(lower, upper, upper);
    EXPECT_FALSE(fixture.of(kWhole));
    fixture.place(upper, upper, upper);
    EXPECT_FALSE(fixture.of(kWhole));
    fixture.place(lower, upper, lower);
    EXPECT_TRUE(fixture.of(kWhole));
}

TEST(EnclosuresTest, Outside)
{
    Fixture fixture(formula_model({continuous(0.0, 1.0)}, {cubic}));
    EXPECT_TRUE(encloses(fixture, 0.0, 1.0, 0.5));
    EXPECT_FALSE(encloses(fixture, -0.5, 1.0, 0.5));
    EXPECT_FALSE(encloses(fixture, 0.0, 1.5, 0.5));
    EXPECT_FALSE(encloses(fixture, 0.0, 1.0, -0.5));
    EXPECT_FALSE(encloses(fixture, 0.0, 1.0, 1.5));
    EXPECT_FALSE(encloses(fixture, 0.0, 1.0, kNotNumber));
}

TEST(EnclosuresTest, Callback)
{
    Fixture fixture(biyos::test::overflowing());
    EXPECT_FALSE(encloses(fixture, 0.0, 1.0, 0.5));
}

TEST(EnclosuresTest, Overflow)
{
    Model model = formula_model({continuous(0.0, kInfinity)}, {exponential, cubic});
    model.add_linear_terms(std::array<Index, 1>{1},
                           std::array<Offset, 2>{0, 1},
                           {{.variable = 0, .coefficient = kHuge}});
    Fixture fixture(std::move(model));
    EXPECT_FALSE(encloses(fixture, 0.0, kInfinity, 1e3));
    EXPECT_TRUE(encloses(fixture, 0.0, kInfinity, 1.0));
    fixture.place(std::array{0.0}, std::array{kInfinity}, std::array{0.0});
    EXPECT_FALSE(fixture.of(std::array{Part{.function = 1, .weight = kHuge, .side = 0.0}}));
    EXPECT_TRUE(fixture.of(std::array{Part{.function = 1, .weight = 1.0, .side = 0.0}}));
}

}
