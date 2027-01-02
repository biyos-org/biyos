#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "formula.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

namespace
{

using biyos::Constraint;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::VariableKind;
using biyos::solver::nlp::Bound;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Openings;
using biyos::solver::nlp::Proved;
using biyos::solver::nlp::Region;
using biyos::test::affine;
using biyos::test::continuous;
using biyos::test::Formula;
using biyos::test::formula_model;
using biyos::test::Harness;
using biyos::test::Nodes;
using biyos::test::power;
using biyos::test::unary;

constexpr std::array kOrigin{0.0};
constexpr std::array kRegions{Region::Accepted, Region::Exact};
constexpr std::array kPulls{-1.0, 1.0};
constexpr Real kShift = 7e-7;
constexpr Real kSliver = 5e-7;
constexpr Real kE = std::numbers::e;

Offset entropy(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_ENT, x[0]);
}

Offset root(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_NEG, unary(model, BIYOS_OP_SQRT, x[0]));
}

Offset barrier(Model &model, Nodes x)
{
    return affine(model, 0.0, {unary(model, BIYOS_OP_LOG, x[0]), x[0]}, {-1.0, 1.0});
}

Offset exponential(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_EXP, x[0]);
}

Offset last(Model &, Nodes x)
{
    return x.back();
}

Offset opposite(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_NEG, x[0]);
}

Offset above(Model &model, Nodes x)
{
    return affine(model, 0.0, {exponential(model, x), x[1]}, {1.0, -1.0});
}

Offset shifted(Model &model, Nodes x)
{
    return power(model, affine(model, kShift, {x[0]}, {1.0}), 3.0);
}

Constraint below(Real side)
{
    return {.function = 1, .lower = -kInfinity, .upper = side};
}

Model limited(Real lower)
{
    const std::array rows{Constraint{.function = 1, .lower = lower, .upper = kE}};
    return formula_model({continuous(0.0, 5.0)}, {opposite, exponential}, rows);
}

Model cliff(Real least, Real upper)
{
    Model model = formula_model({continuous(0.0, upper)}, {last, root});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    model.add_constraints(
        std::array{below(1.0), Constraint{.function = 2, .lower = least, .upper = kInfinity}});
    return model;
}

Estimate limited_at(Real lower, Real y)
{
    Harness harness(limited(lower), Region::Exact);
    const Proved flags = harness.proved();
    harness.sides.front().lower = false;
    return harness.estimate(flags, std::array{1.0}, std::array{y});
}

bool proves(const Estimate &estimate)
{
    return estimate.proved && std::isfinite(estimate.value);
}

void expect_close(const Estimate &estimate, Real optimum)
{
    EXPECT_TRUE(estimate.proved);
    EXPECT_LE(estimate.value, optimum);
    EXPECT_NEAR(estimate.value, optimum, 1e-12);
}

TEST(EdgeTest, Steep)
{
    for (const Formula formula : {entropy, root, barrier})
    {
        Harness harness(formula_model({continuous(0.0, 1.0)}, {formula}), Region::Exact);
        EXPECT_FALSE(proves(harness.estimate(kOrigin, {})));
        EXPECT_TRUE(proves(harness.estimate(std::array{0.5}, {})));
    }
}

TEST(EdgeTest, Below)
{
    Harness harness(formula_model({continuous(0.0, 1.0)}, {barrier}));
    EXPECT_FALSE(proves(harness.estimate(std::array{-1.0}, {})));
    EXPECT_FALSE(proves(harness.estimate(kOrigin, {})));
}

TEST(EdgeTest, Pinned)
{
    Harness harness(formula_model({continuous(0.0, 0.0)}, {root}), Region::Exact);
    expect_close(harness.estimate(kOrigin, {}), 0.0);
}

TEST(EdgeTest, Epigraph)
{
    const auto free = continuous(-kInfinity, kInfinity);
    const std::array rows{below(0.0)};
    for (const Region region : kRegions)
    {
        Harness harness(formula_model({continuous(0.0, 1.0), free}, {last, above}, rows), region);
        EXPECT_FALSE(proves(harness.estimate(std::array{0.0, 1.0}, std::array{-1.0})));
    }
}

TEST(EdgeTest, Infeasible)
{
    for (const Real side : {0.5, 1.5})
    {
        const std::array rows{below(side)};
        for (const Region region : kRegions)
        {
            Harness harness(formula_model({continuous(0.0, kInfinity)}, {last, exponential}, rows),
                            region);
            EXPECT_EQ(harness.infeasible(kOrigin, std::array{-1.0}), side < 1.0);
            EXPECT_FALSE(harness.infeasible(kOrigin, std::array{1.0}));
        }
    }
}

TEST(EdgeTest, Sides)
{
    for (const Real lower : {1.0, kE})
    {
        expect_close(limited_at(lower, -1.0 / kE), -1.0);
        expect_close(limited_at(lower, 1.0 / kE), -5.0);
    }
}

TEST(EdgeTest, Retried)
{
    Harness accepted(cliff(0.5, 1.0));
    EXPECT_FALSE(proves(accepted.estimate(kOrigin, kPulls)));
    Harness exact(cliff(0.5, 1.0), Region::Exact);
    expect_close(exact.estimate(kOrigin, kPulls), 0.5);
}

TEST(EdgeTest, Refuted)
{
    for (const Region region : kRegions)
    {
        Harness harness(cliff(2.0, 1.0), region);
        EXPECT_TRUE(harness.infeasible(kOrigin, kPulls));
    }
}

TEST(EdgeTest, Openings)
{
    Harness harness(cliff(2.0, kInfinity));
    Bound bound = harness.bound(harness.proved(false));
    const std::array x{1.0};
    const std::optional<Openings> found =
        bound.openings(harness.node(x, kPulls), 0.0, {}, harness.timing);
    ASSERT_TRUE(found);
    EXPECT_TRUE(std::ranges::equal(found->rows, std::array{0.0, kPulls[1]}));
    ASSERT_EQ(found->columns.size(), 1U);
    EXPECT_NEAR(found->columns[0].excess, -kPulls[1], 1e-12);
}

TEST(EdgeTest, Outside)
{
    const biyos::Variable whole{.kind = VariableKind::Integer, .lower = kSliver, .upper = 2.0};
    const std::array lower{0.0};
    const std::array upper{2.0};
    const std::array own{biyos::Band{}};
    for (const Region region : kRegions)
    {
        Harness harness(formula_model({whole}, {shifted}), region);
        Bound bound = harness.bound(harness.proved());
        const biyos::ipm::Bounds box{.lower = lower, .upper = upper, .own = own};
        const Estimate found = bound.estimate({.box = box, .x = lower, .rows = {}}, harness.timing);
        EXPECT_EQ(proves(found), region == Region::Exact);
    }
}

}
