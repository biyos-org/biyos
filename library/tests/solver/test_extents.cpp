#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "formula.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/build/extents.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::Constraint;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::ipm::Extent;
using biyos::solver::Result;
using biyos::solver::nlp::extents_of;
using biyos::test::affine;
using biyos::test::combined;
using biyos::test::constant;
using biyos::test::continuous;
using biyos::test::Formula;
using biyos::test::formula_model;
using biyos::test::Nodes;
using biyos::test::power;
using biyos::test::unary;

using Reals = std::vector<Real>;
using Extents = std::vector<Extent>;

constexpr Variable kUnit{.kind = VariableKind::Continuous, .lower = 0.0, .upper = 1.0};
constexpr Real kOver = 2.0 + 3e-6;
constexpr Real kShift = 14.7;
constexpr Real kNarrow = 1e-7;
constexpr Real kRounding = 1e-14;
constexpr int kPasses = 20;
constexpr Real kNear = 1e-5;

Offset concave(Model &model, Nodes x)
{
    return power(model, x[0], 0.6);
}

Offset shifted(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_LOG, affine(model, -kShift, {x[0]}, {1.0}));
}

Offset mirrored(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_SQRT, affine(model, kShift, {x[0]}, {-1.0}));
}

Offset negated(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_SQRT, unary(model, BIYOS_OP_NEG, x[0]));
}

Offset arcsine(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_ASIN, x[0]);
}

Offset reciprocal(Model &model, Nodes x)
{
    return combined(model, BIYOS_OP_DIV, {constant(model, 1.0), x[0]});
}

Offset inverse(Model &model, Nodes x)
{
    return power(model, x[0], -1.0);
}

Offset raised(Model &model, Nodes x)
{
    return combined(model, BIYOS_OP_POW, {x[0], x[1]});
}

Offset product(Model &model, Nodes x)
{
    return unary(model,
                 BIYOS_OP_SQRT,
                 model.add_node(BIYOS_OP_PROD, std::array{x[0], x[1]}, std::array{1.0}));
}

Offset vanishing(Model &model, Nodes x)
{
    const Offset gone = unary(model, BIYOS_OP_EXP, affine(model, 0.0, {x[0]}, {-1e4}));
    return power(model, unary(model, BIYOS_OP_NEG, gone), 1.5);
}

Offset cubed(Model &model, Nodes x)
{
    return power(model, x[0], 3.0);
}

Offset branched(Model &model, Nodes x)
{
    const Offset above = model.add_node(BIYOS_OP_GE, std::array{x[1], constant(model, 0.5)}, {});
    const Offset root = unary(model, BIYOS_OP_SQRT, x[0]);
    return model.add_node(BIYOS_OP_IF, std::array{above, x[0], root}, {});
}

Offset total(Model &model, Nodes x)
{
    return affine(model, 0.0, {x[0], x[1]}, {1.0, 1.0});
}

void expect_extent(Extent found, Extent expected)
{
    EXPECT_EQ(found.lower, expected.lower);
    EXPECT_EQ(found.upper, expected.upper);
}

class ExtentTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Extents extents(const Model &model, const std::vector<Variable> &variables) const
    {
        Reals lower;
        Reals upper;
        for (const Variable &variable : variables)
        {
            lower.push_back(variable.lower);
            upper.push_back(variable.upper);
        }
        const std::vector<Band> own(variables.size());
        const Lookup lookup(env.options());
        return extents_of(model,
                          std::array<Index, 1>{0},
                          {.lower = lower, .upper = upper, .own = own},
                          Tolerances(lookup));
    }

    Extents extents(Formula formula, const std::vector<Variable> &variables) const
    {
        return extents(formula_model(variables, {formula}), variables);
    }

    Extent extent(Formula formula, Real lower, Real upper) const
    {
        return extents(formula, {continuous(lower, upper)}).front();
    }

    Result solve(const Model &model, const Reals &start)
    {
        Session session(env);
        session.change() = model;
        return biyos::solver::solve(session, start);
    }

    Env env;
};

}

TEST_F(ExtentTest, Lower)
{
    expect_extent(extent(concave, 0.0, 10.0), {.lower = 0.0});
    expect_extent(extent(shifted, kShift, kInfinity), {.lower = kShift});
    expect_extent(extent(arcsine, -1.0, 0.5), {.lower = -1.0});
}

TEST_F(ExtentTest, Upper)
{
    expect_extent(extent(mirrored, 0.0, kShift), {.upper = kShift});
    expect_extent(extent(negated, -10.0, 0.0), {.upper = 0.0});
    expect_extent(extent(arcsine, -0.5, 1.0), {.upper = 1.0});
}

TEST_F(ExtentTest, Both)
{
    expect_extent(extent(arcsine, -1.0, 1.0), {.lower = -1.0, .upper = 1.0});
}

TEST_F(ExtentTest, Pole)
{
    expect_extent(extent(reciprocal, 0.0, 1.0), {.lower = 0.0});
    expect_extent(extent(reciprocal, -1.0, 0.0), {.upper = 0.0});
    expect_extent(extent(reciprocal, -1.0, 1.0), {});
    expect_extent(extent(inverse, 0.0, 1.0), {.lower = 0.0});
    expect_extent(extent(inverse, -1.0, 0.0), {.upper = 0.0});
}

TEST_F(ExtentTest, Crossing)
{
    const Formula bump = [](Model &model, Nodes x)
    {
        const Offset gap = affine(model, 0.0, {x[0], power(model, x[0], 2.0)}, {1.0, -1.0});
        return combined(model, BIYOS_OP_DIV, {constant(model, 1.0), gap});
    };
    const Formula tangent = [](Model &model, Nodes x) { return unary(model, BIYOS_OP_TAN, x[0]); };
    expect_extent(extent(bump, 0.0, 1.0), {});
    expect_extent(extent(tangent, 0.0, std::numbers::pi / 2.0), {});
}

TEST_F(ExtentTest, Exponent)
{
    const Variable base = continuous(0.0, 1.0);
    const Extents open = extents(raised, {base, continuous(0.5, 2.0)});
    expect_extent(open[0], {.lower = 0.0});
    expect_extent(open[1], {});
    expect_extent(extents(raised, {base, continuous(0.5, 0.5)})[0], {.lower = 0.0});
    expect_extent(extents(raised, {base, continuous(2.0, 2.0)})[0], {});
}

TEST_F(ExtentTest, Within)
{
    const Real low = extent(concave, kNarrow, 1.0).lower;
    EXPECT_GE(low, 0.0);
    EXPECT_LE(low, 1e-9 * kNarrow);
    const Real high = extent(mirrored, 0.0, kShift - kNarrow).upper;
    EXPECT_LE(high, kShift);
    EXPECT_GE(high, kShift - 1e-7 * kNarrow);
}

TEST_F(ExtentTest, Outside)
{
    expect_extent(extent(concave, -kNarrow, 1.0), {.lower = -kNarrow});
    expect_extent(extent(concave, -1.0, 1.0), {});
}

TEST_F(ExtentTest, Free)
{
    expect_extent(extent(concave, 1e-3, 1.0), {});
    expect_extent(extent(cubed, 0.0, 1.0), {});
    expect_extent(extent(vanishing, 1.0, 2.0), {});
    expect_extent(extent(concave, -kInfinity, kInfinity), {});
}

TEST_F(ExtentTest, Several)
{
    const Extents free = extents(product, {kUnit, kUnit});
    expect_extent(free[0], {});
    expect_extent(free[1], {});
    const Extents fixed = extents(product, {kUnit, continuous(0.5, 0.5)});
    expect_extent(fixed[0], {.lower = 0.0});
    expect_extent(fixed[1], {});
}

TEST_F(ExtentTest, Nested)
{
    const Formula root = [](Model &model, Nodes x)
    {
        const Offset log = unary(model, BIYOS_OP_LOG, x[0]);
        return unary(model, BIYOS_OP_SQRT, affine(model, 0.0, {log, x[0]}, {1.0, 1e-3}));
    };
    Real edge = 1.0;
    for (int k = 0; k < kPasses; ++k)
    {
        edge = std::exp(-1e-3 * edge);
    }
    const Real low = extent(root, edge + kNarrow, 2.0).lower;
    EXPECT_GE(low, edge - kRounding);
    EXPECT_LE(low, edge + kRounding);
}

TEST_F(ExtentTest, Branch)
{
    const std::vector<Variable> unsure{kUnit, kUnit};
    const std::vector<Variable> taken{kUnit, continuous(0.0, 0.25)};
    const std::vector<Variable> untaken{kUnit, continuous(0.75, 1.0)};
    expect_extent(extents(branched, unsure)[0], {});
    expect_extent(extents(branched, taken)[0], {.lower = 0.0});
    expect_extent(extents(branched, untaken)[0], {});
}

TEST_F(ExtentTest, Crossed)
{
    expect_extent(extent(concave, kNarrow, 0.0), {.lower = 0.0});
}

TEST_F(ExtentTest, Dead)
{
    Model model = formula_model({kUnit}, {cubed, concave});
    expect_extent(extents(model, {kUnit}).front(), {});
}

TEST_F(ExtentTest, Concave)
{
    const Formula total = [](Model &model, Nodes x)
    { return affine(model, 0.0, {power(model, x[0], 0.6), power(model, x[1], 0.6)}, {1.0, 2.0}); };
    const Formula row = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[0], x[1]}, {1.0, 1.0}); };
    const std::array rows{Constraint{.function = 1, .lower = 1.0, .upper = 1.0}};
    const Variable positive = continuous(0.0, 10.0);
    const Result result =
        solve(formula_model({positive, positive}, {total, row}, rows), {0.9, 0.1});
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claim, Claim::Local);
    EXPECT_NEAR(result.objective, 1.0, kNear);
}

TEST_F(ExtentTest, Shifted)
{
    const Formula cost = [](Model &model, Nodes x)
    {
        const Offset above = affine(model, -kShift, {x[0]}, {1.0});
        return affine(model, 0.0, {power(model, above, 1.2), x[0]}, {1.0, 1.0});
    };
    const Result result = solve(formula_model({continuous(kShift, 100.0)}, {cost}), {20.0});
    EXPECT_EQ(result.termination, TerminationStatus::Optimal);
    EXPECT_NEAR(result.objective, kShift, kNear);
}

TEST_F(ExtentTest, Entropy)
{
    const Formula cost = [](Model &model, Nodes x)
    {
        const Offset log = unary(model, BIYOS_OP_LOG, x[0]);
        const Offset entropy =
            model.add_node(BIYOS_OP_PROD, std::array{x[0], log}, std::array{1.0});
        return affine(model, 0.0, {entropy, x[0], x[1]}, {-1.0, 1.0, 1.0});
    };
    const Variable positive = continuous(0.0, 0.5);
    const Result result = solve(formula_model({positive, positive}, {cost}), {0.1, 0.1});
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
    EXPECT_NEAR(result.objective, 0.0, kNear);
}

TEST_F(ExtentTest, Unused)
{
    const Formula cost = [](Model &model, Nodes x)
    {
        unary(model,
              BIYOS_OP_SQRT,
              model.add_node(BIYOS_OP_PROD, std::array{x[0], x[1]}, std::array{1.0}));
        const Offset squares =
            affine(model, 0.0, {power(model, x[0], 2.0), power(model, x[1], 2.0)}, {0.5, 0.25});
        return affine(model, 0.0, {x[0], x[1], squares}, {-1.0, 1.0, 1.0});
    };
    const std::array rows{Constraint{.function = 1, .lower = kOver, .upper = kOver}};
    const Result result = solve(formula_model({kUnit, kUnit}, {cost, total}, rows), {0.5, 0.5});
    EXPECT_EQ(result.termination, TerminationStatus::Optimal);
}

TEST_F(ExtentTest, Away)
{
    const Formula cost = [](Model &model, Nodes x)
    { return affine(model, 0.0, {product(model, x)}, {-1.0}); };
    const std::array rows{Constraint{.function = 1, .lower = kOver, .upper = kOver}};
    const Result result = solve(formula_model({kUnit, kUnit}, {cost, total}, rows), {0.5, 0.5});
    EXPECT_EQ(result.termination, TerminationStatus::LocallySolved);
}

TEST_F(ExtentTest, Room)
{
    const Formula cost = [](Model &model, Nodes x)
    { return affine(model, 0.0, {unary(model, BIYOS_OP_SQRT, x[0]), x[1]}, {-1.0, 1.0}); };
    const Formula row = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[0], x[1]}, {1e3, 1.0}); };
    const std::array rows{Constraint{.function = 1, .lower = 0.0, .upper = 0.0}};
    const std::vector<Variable> box{continuous(1e-7, 10.0), continuous(0.0, 10.0)};
    const Result result = solve(formula_model(box, {cost, row}, rows), {1.0, 1.0});
    EXPECT_NE(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_NE(result.claim, Claim::None);
}

TEST_F(ExtentTest, Binary)
{
    const Formula cost = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[1], unary(model, BIYOS_OP_LOG, x[0])}, {10.0, -0.01}); };
    const Formula row = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[0], x[1]}, {100.0, -100.0}); };
    const std::array rows{Constraint{.function = 1, .lower = -kInfinity, .upper = 0.0}};
    const Variable open{.kind = VariableKind::Binary, .lower = 0.0, .upper = 1.0};
    const std::vector<Variable> box{continuous(kNarrow, 1.0), open};
    const Result result = solve(formula_model(box, {cost, row}, rows), {0.0, 0.0});
    EXPECT_NE(result.claim, Claim::None);
    EXPECT_LT(result.objective, 1.0);
}

TEST_F(ExtentTest, Untaken)
{
    const Formula cost = [](Model &model, Nodes x)
    { return affine(model, 0.0, {branched(model, x), x[0], x[1]}, {1.0, 1.0, 1.0}); };
    const Formula row = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[0], x[1]}, {1e3, 1.0}); };
    const std::array rows{Constraint{.function = 1, .lower = 1.0 - 5e-6, .upper = 1.0 - 5e-6}};
    const std::vector<Variable> box{continuous(0.0, 10.0), continuous(1.0, 10.0)};
    const Result result = solve(formula_model(box, {cost, row}, rows), {1.0, 1.0});
    EXPECT_NE(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_NE(result.claim, Claim::None);
}

TEST_F(ExtentTest, Apart)
{
    const Formula cost = [](Model &model, Nodes x)
    {
        const Offset gap = affine(model, 0.0, {x[0], x[1]}, {1.0, -1.0});
        return affine(model, 0.0, {unary(model, BIYOS_OP_SQRT, gap), x[0]}, {-1.0, 1.0});
    };
    const Formula row = [](Model &model, Nodes x)
    { return affine(model, 0.0, {x[0], x[2]}, {1e3, 1.0}); };
    const std::array rows{Constraint{.function = 1, .lower = -5e-6, .upper = -5e-6}};
    const std::vector<Variable> box{continuous(0.0, 10.0),
                                    continuous(-1.0, 0.0),
                                    continuous(0.0, 10.0)};
    const Result result = solve(formula_model(box, {cost, row}, rows), {1.0, -0.5, 1.0});
    EXPECT_NE(result.termination, TerminationStatus::LocallyInfeasible);
    EXPECT_NE(result.claim, Claim::None);
}
