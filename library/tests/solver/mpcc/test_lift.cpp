#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "derivatives.hpp"
#include "ipm/form/pair.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/build/problem.hpp"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::Complement;
using biyos::Env;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::to_size;
using biyos::ipm::Side;
using biyos::ipm::value_of;
using biyos::solver::mpcc::Carrier;
using biyos::solver::mpcc::Column;
using biyos::solver::mpcc::Lift;
using biyos::solver::mpcc::Link;
using biyos::solver::mpcc::Row;
using biyos::solver::mpcc::Unit;
using biyos::solver::nlp::Problem;
using biyos::test::continuous;
using biyos::test::expect_hessian;
using biyos::test::expect_jacobian;
using biyos::test::rows_of;

using Reals = std::vector<Real>;

constexpr Index kBounded = 0;
constexpr Index kMultiplier = 1;
constexpr Index kRow = 2;
constexpr Real kLower = -1.0;
constexpr Real kUpper = 2.0;
constexpr Real kAbsolute = 1e-4;
constexpr Real kRelative = 1e-5;
const Reals kStart{0.0, -3.0};
const Reals kPoint{0.7, -0.4};

Model base()
{
    Model model;
    model.add_variables(
        std::array{continuous(-kInfinity, kInfinity), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{1.0, 2.0, 0.0},
                        std::array<Offset, 4>{0, 1, 2, 3},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{kMultiplier},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 1, .coefficient = 1.0}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = kRow, .lower = -5.0, .upper = 5.0}});
    return model;
}

Model complemented(Real lower, Real upper)
{
    Model model = base();
    model.add_complements(std::array{Complement{.function = kBounded,
                                                .lower = lower,
                                                .upper = upper,
                                                .multiplier = kMultiplier}});
    model.set_tolerances(Family::Complement,
                         std::array<Index, 1>{0},
                         std::array{kAbsolute},
                         std::array{kRelative});
    return model;
}

Model reciprocal(Real lower, Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(lower, upper)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0)};
    const std::array inverse{model.add_node(BIYOS_OP_CPOW, x, std::array{-1.0})};
    model.attach_expressions(std::array<Index, 1>{1}, inverse);
    model.add_complements(
        std::array{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    return model;
}

Model paired(Real lower, Real upper)
{
    Model model = complemented(lower, upper);
    model.set_constants(std::array<Index, 1>{kBounded}, std::array{0.0});
    model.set_variables(std::array<Index, 1>{0}, std::array{continuous(lower, upper)});
    model.set_tolerances(Family::Variable,
                         std::array<Index, 1>{0},
                         std::array{kAbsolute},
                         std::array{kRelative});
    return model;
}

void expect_column(const Column &column, Real lower, Real upper, Unit unit)
{
    EXPECT_EQ(column.lower, lower);
    EXPECT_EQ(column.upper, upper);
    EXPECT_EQ(column.unit.row, unit.row);
    EXPECT_EQ(column.unit.coefficient, unit.coefficient);
    EXPECT_EQ(column.own.absolute, kAbsolute);
    EXPECT_EQ(column.own.relative, kRelative);
}

void expect_row(const Row &row, Index function, Real value)
{
    EXPECT_EQ(row.function, function);
    EXPECT_EQ(row.lower, value);
    EXPECT_EQ(row.upper, value);
    EXPECT_EQ(row.own.absolute, kAbsolute);
    EXPECT_EQ(row.own.relative, kRelative);
}

void expect_link(const Link &link, Index record, Index a, Index b)
{
    EXPECT_EQ(link.record, record);
    EXPECT_EQ(link.a.carrier, Carrier::Row);
    EXPECT_EQ(link.a.index, a);
    EXPECT_EQ(link.b, b);
}

void expect_held(const Link &link, Index variable, Index b)
{
    EXPECT_EQ(link.record, 0);
    EXPECT_EQ(link.a.carrier, Carrier::Variable);
    EXPECT_EQ(link.a.index, variable);
    EXPECT_EQ(link.b, b);
}

void expect_side(const Side &side, Index variable, Real sign, Real bound)
{
    EXPECT_EQ(side.variable, variable);
    EXPECT_EQ(side.sign, sign);
    EXPECT_EQ(side.bound, bound);
}

void expect_lifted(const Lift &lifted, Real lower)
{
    ASSERT_EQ(lifted.rows.size(), 2U);
    expect_row(lifted.rows[0], kBounded, 0.0);
    ASSERT_EQ(lifted.links.size(), 1U);
    expect_link(lifted.links[0], 0, 1, 2);
    expect_side(lifted.pairs[0].p, 2, 1.0, lower);
}

Reals lifted_rows(Problem &problem, const Lift &lift)
{
    const Reals rows = rows_of(problem, lift.start);
    return {rows.begin() + lift.prefix.rows, rows.end()};
}

class LiftTest : public ::testing::Test
{
  protected:
    Lift lift(const Model &model, const Reals &start)
    {
        evaluation_ = std::make_unique<Evaluation>(model, env.stream(), env.pool());
        return biyos::solver::mpcc::lift(model, *evaluation_, lookup, start);
    }

    Problem adapt(const Model &model, const Lift &lifted)
    {
        return Problem(model, *evaluation_, lookup, lifted);
    }

    Env env;
    Lookup lookup{env.options()};

  private:
    std::unique_ptr<Evaluation> evaluation_;
};

TEST_F(LiftTest, Empty)
{
    const Model model = base();
    const Lift lifted = lift(model, kStart);
    EXPECT_EQ(lifted.prefix.variables, 2);
    EXPECT_EQ(lifted.prefix.rows, 1);
    EXPECT_TRUE(lifted.columns.empty());
    EXPECT_TRUE(lifted.rows.empty());
    EXPECT_TRUE(lifted.pairs.empty());
    EXPECT_EQ(lifted.start, kStart);
}

TEST_F(LiftTest, Lower)
{
    const Model model = complemented(kLower, kInfinity);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 2U);
    expect_row(lifted.rows[0], kBounded, 0.0);
    expect_row(lifted.rows[1], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 2U);
    expect_column(lifted.columns[0], kLower, kInfinity, {.row = 1, .coefficient = -1.0});
    expect_column(lifted.columns[1], 0.0, kInfinity, {.row = 2, .coefficient = -1.0});
    ASSERT_EQ(lifted.pairs.size(), 1U);
    expect_side(lifted.pairs[0].p, 2, 1.0, kLower);
    expect_side(lifted.pairs[0].q, 3, 1.0, 0.0);
    EXPECT_EQ(lifted.start, (Reals{0.0, -3.0, 1.0, -1.0}));
}

TEST_F(LiftTest, Upper)
{
    const Model model = complemented(-kInfinity, kUpper);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 2U);
    expect_row(lifted.rows[0], kBounded, 0.0);
    expect_row(lifted.rows[1], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 2U);
    expect_column(lifted.columns[0], -kInfinity, kUpper, {.row = 1, .coefficient = -1.0});
    expect_column(lifted.columns[1], -kInfinity, 0.0, {.row = 2, .coefficient = -1.0});
    ASSERT_EQ(lifted.pairs.size(), 1U);
    expect_side(lifted.pairs[0].p, 2, -1.0, kUpper);
    expect_side(lifted.pairs[0].q, 3, -1.0, 0.0);
    EXPECT_EQ(lifted.start, (Reals{0.0, -3.0, 1.0, -1.0}));
}

TEST_F(LiftTest, Box)
{
    const Model model = complemented(kLower, kUpper);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 2U);
    expect_row(lifted.rows[0], kBounded, 0.0);
    expect_row(lifted.rows[1], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 3U);
    expect_column(lifted.columns[0], kLower, kUpper, {.row = 1, .coefficient = -1.0});
    expect_column(lifted.columns[1], 0.0, kInfinity, {.row = 2, .coefficient = -1.0});
    expect_column(lifted.columns[2], 0.0, kInfinity, {.row = 2, .coefficient = 1.0});
    ASSERT_EQ(lifted.pairs.size(), 2U);
    expect_side(lifted.pairs[0].p, 2, 1.0, kLower);
    expect_side(lifted.pairs[0].q, 3, 1.0, 0.0);
    expect_side(lifted.pairs[1].p, 2, -1.0, kUpper);
    expect_side(lifted.pairs[1].q, 4, 1.0, 0.0);
    EXPECT_EQ(lifted.start, (Reals{0.0, -3.0, 1.0, 0.0, 1.0}));
}

TEST_F(LiftTest, Pinned)
{
    const Model model = complemented(kUpper, kUpper);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    expect_row(lifted.rows[0], kBounded, kUpper);
    EXPECT_TRUE(lifted.columns.empty());
    EXPECT_TRUE(lifted.pairs.empty());
    EXPECT_EQ(lifted.start, kStart);
}

TEST_F(LiftTest, Free)
{
    const Model model = complemented(-kInfinity, kInfinity);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    expect_row(lifted.rows[0], kMultiplier, 0.0);
    EXPECT_TRUE(lifted.columns.empty());
    EXPECT_TRUE(lifted.pairs.empty());
    EXPECT_EQ(lifted.start, kStart);
}

TEST_F(LiftTest, Split)
{
    const Model model = complemented(kLower, kUpper);
    const Lift lifted = lift(model, kStart);
    const Reals x{0.0, 0.0, kLower, 1.0, 0.5};
    EXPECT_EQ(value_of(lifted.pairs[0].p, x), 0.0);
    EXPECT_EQ(value_of(lifted.pairs[1].p, x), kUpper - kLower);
    EXPECT_GT(value_of(lifted.pairs[1].p, x) * value_of(lifted.pairs[1].q, x), 0.0);
}

TEST_F(LiftTest, Outside)
{
    const Model model = reciprocal(1.0, 2.0);
    EXPECT_EQ(lift(model, {0.0}).start, (Reals{0.0, 1.0, 1.0}));
    EXPECT_EQ(lift(model, {4.0}).start, (Reals{4.0, 2.0, 0.5}));
}

TEST_F(LiftTest, Undefined)
{
    const Model model = reciprocal(0.0, kInfinity);
    EXPECT_EQ(lift(model, {0.0}).start, (Reals{0.0, 0.0}));
}

TEST_F(LiftTest, PairedLower)
{
    const Model model = paired(kLower, kInfinity);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    expect_row(lifted.rows[0], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 1U);
    expect_column(lifted.columns[0], 0.0, kInfinity, {.row = 1, .coefficient = -1.0});
    ASSERT_EQ(lifted.pairs.size(), 1U);
    expect_side(lifted.pairs[0].p, 0, 1.0, kLower);
    expect_side(lifted.pairs[0].q, 2, 1.0, 0.0);
    ASSERT_EQ(lifted.links.size(), 1U);
    expect_held(lifted.links[0], 0, 1);
    EXPECT_EQ(lifted.start, (Reals{0.0, -3.0, -1.0}));
}

TEST_F(LiftTest, PairedUpper)
{
    const Model model = paired(-kInfinity, kUpper);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    expect_row(lifted.rows[0], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 1U);
    expect_column(lifted.columns[0], -kInfinity, 0.0, {.row = 1, .coefficient = -1.0});
    ASSERT_EQ(lifted.pairs.size(), 1U);
    expect_side(lifted.pairs[0].p, 0, -1.0, kUpper);
    expect_side(lifted.pairs[0].q, 2, -1.0, 0.0);
    ASSERT_EQ(lifted.links.size(), 1U);
    expect_held(lifted.links[0], 0, 1);
}

TEST_F(LiftTest, PairedBox)
{
    const Model model = paired(kLower, kUpper);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    expect_row(lifted.rows[0], kMultiplier, 0.0);
    ASSERT_EQ(lifted.columns.size(), 2U);
    ASSERT_EQ(lifted.pairs.size(), 2U);
    expect_side(lifted.pairs[0].p, 0, 1.0, kLower);
    expect_side(lifted.pairs[0].q, 2, 1.0, 0.0);
    expect_side(lifted.pairs[1].p, 0, -1.0, kUpper);
    expect_side(lifted.pairs[1].q, 3, 1.0, 0.0);
    ASSERT_EQ(lifted.links.size(), 1U);
    expect_held(lifted.links[0], 0, 1);
    EXPECT_EQ(lifted.start, (Reals{0.0, -3.0, 0.0, 1.0}));
}

TEST_F(LiftTest, Unpaired)
{
    Model shifted = paired(kLower, kInfinity);
    shifted.set_constants(std::array<Index, 1>{kBounded}, std::array{1.0});
    Model scaled = paired(kLower, kInfinity);
    scaled.set_linear_coefficients(std::array<Offset, 1>{0}, std::array{2.0});
    Model curved = paired(kLower, kInfinity);
    curved.add_quadratic_terms(std::array<Index, 1>{kBounded},
                               std::array<Offset, 2>{0, 1},
                               {{.row = 0, .column = 0, .coefficient = 1.0}});
    Model wider = paired(kLower, kInfinity);
    wider.set_variables(std::array<Index, 1>{0}, std::array{continuous(-kInfinity, kInfinity)});
    Model looser = paired(kLower, kInfinity);
    looser.set_tolerances(Family::Variable,
                          std::array<Index, 1>{0},
                          std::array{kAbsolute},
                          std::array{2.0 * kRelative});
    Model tighter = paired(kLower, kInfinity);
    tighter.set_tolerances(Family::Variable,
                           std::array<Index, 1>{0},
                           std::array{2.0 * kAbsolute},
                           std::array{kRelative});
    Model summed = paired(kLower, kInfinity);
    summed.add_linear_terms(std::array<Index, 1>{kBounded},
                            std::array<Offset, 2>{0, 1},
                            {{.variable = 1, .coefficient = 1.0}});
    Model negated = paired(kLower, kInfinity);
    negated.set_linear_coefficients(std::array<Offset, 1>{0}, std::array{-1.0});
    Model padded = paired(kLower, kInfinity);
    padded.add_linear_terms(std::array<Index, 1>{kBounded},
                            std::array<Offset, 2>{0, 1},
                            {{.variable = 1, .coefficient = 0.0}});
    for (const Model *model :
         {&shifted, &scaled, &curved, &wider, &looser, &tighter, &summed, &negated, &padded})
    {
        expect_lifted(lift(*model, kStart), kLower);
    }
}

TEST_F(LiftTest, SignedZero)
{
    Model bound = paired(0.0, kInfinity);
    bound.set_variables(std::array<Index, 1>{0}, std::array{continuous(-0.0, kInfinity)});
    expect_lifted(lift(bound, kStart), 0.0);
    Model constant = paired(0.0, kInfinity);
    constant.set_constants(std::array<Index, 1>{kBounded}, std::array{-0.0});
    expect_lifted(lift(constant, kStart), 0.0);
}

TEST_F(LiftTest, Merged)
{
    Model model = paired(kLower, kInfinity);
    model.set_linear_coefficients(std::array<Offset, 1>{0}, std::array{0.5});
    expect_lifted(lift(model, kStart), kLower);
    model.add_linear_terms(std::array<Index, 1>{kBounded},
                           std::array<Offset, 2>{0, 1},
                           {{.variable = 0, .coefficient = 0.5}});
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.rows.size(), 1U);
    ASSERT_EQ(lifted.links.size(), 1U);
    expect_held(lifted.links[0], 0, 1);
}

TEST_F(LiftTest, Twice)
{
    Model model = paired(kLower, kInfinity);
    model.add_complements(std::array{
        Complement{.function = kBounded, .lower = kLower, .upper = kInfinity, .multiplier = kRow}});
    model.set_tolerances(Family::Complement,
                         std::array<Index, 1>{1},
                         std::array{kAbsolute},
                         std::array{kRelative});
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.links.size(), 2U);
    expect_held(lifted.links[0], 0, 1);
    expect_link(lifted.links[1], 1, 2, 3);
    ASSERT_EQ(lifted.pairs.size(), 2U);
    expect_side(lifted.pairs[0].p, 0, 1.0, kLower);
    expect_side(lifted.pairs[1].p, 3, 1.0, kLower);
}

TEST_F(LiftTest, PairedDerivatives)
{
    const Model model = paired(kLower, kUpper);
    const Lift lifted = lift(model, kPoint);
    Problem problem = adapt(model, lifted);
    EXPECT_EQ(problem.shape().variables, 4);
    EXPECT_EQ(problem.shape().rows, 2);
    const Reals x{0.7, -0.4, 0.3, 0.6};
    expect_jacobian(problem, x);
    expect_hessian(problem, x, 0.5, {0.3, -0.8});
}

TEST_F(LiftTest, Start)
{
    const std::array records{
        std::array{kLower, kInfinity},
        std::array{-kInfinity, kUpper},
        std::array{kLower, kUpper},
    };
    for (const std::array<Real, 2> &bounds : records)
    {
        const Model model = complemented(bounds[0], bounds[1]);
        for (const Reals &start : {kStart, kPoint})
        {
            const Lift lifted = lift(model, start);
            Problem problem = adapt(model, lifted);
            EXPECT_EQ(lifted_rows(problem, lifted), Reals(lifted.rows.size(), 0.0));
            const std::span<const Real> rows = problem.multiplier_starts().rows;
            EXPECT_EQ(Reals(rows.begin() + 1, rows.end()), Reals(lifted.rows.size(), 0.0));
        }
    }
}

TEST_F(LiftTest, Shared)
{
    Model model = base();
    model.add_complements(std::array{
        Complement{.function = kBounded,
                   .lower = kLower,
                   .upper = kInfinity,
                   .multiplier = kMultiplier},
        Complement{.function = kBounded, .lower = -kInfinity, .upper = kUpper, .multiplier = kRow},
    });
    const Lift lifted = lift(model, kPoint);
    ASSERT_EQ(lifted.columns.size(), 4U);
    ASSERT_EQ(lifted.pairs.size(), 2U);
    EXPECT_EQ(lifted.pairs[0].p.variable, 2);
    EXPECT_EQ(lifted.pairs[1].p.variable, 4);
    Problem problem = adapt(model, lifted);
    EXPECT_EQ(problem.shape().variables, 6);
    EXPECT_EQ(problem.shape().rows, 5);
    const biyos::linalg::Columns &jacobian = problem.jacobian_pattern();
    const std::span<const Index> first = jacobian.rows().first(to_size(jacobian.starts()[1]));
    EXPECT_EQ(std::vector<Index>(first.begin(), first.end()), (std::vector<Index>{1, 2, 3}));
    expect_jacobian(problem, {0.7, -0.4, 1.2, 0.3, -0.5, 0.9});
}

TEST_F(LiftTest, Links)
{
    Model model = base();
    EXPECT_TRUE(lift(model, kStart).links.empty());
    const std::array records{
        Complement{.function = kBounded,
                   .lower = kLower,
                   .upper = kInfinity,
                   .multiplier = kMultiplier},
        Complement{.function = kBounded, .lower = kUpper, .upper = kUpper, .multiplier = kRow},
        Complement{.function = kRow, .lower = kLower, .upper = kUpper, .multiplier = kBounded},
        Complement{.function = kRow,
                   .lower = -kInfinity,
                   .upper = kInfinity,
                   .multiplier = kMultiplier},
        Complement{.function = kRow, .lower = -kInfinity, .upper = kUpper, .multiplier = kRow},
    };
    model.add_complements(records);
    const Lift lifted = lift(model, kStart);
    ASSERT_EQ(lifted.links.size(), 3U);
    expect_link(lifted.links[0], 0, 1, 2);
    expect_link(lifted.links[1], 2, 4, 5);
    expect_link(lifted.links[2], 4, 7, 8);
}

TEST_F(LiftTest, Derivatives)
{
    const Model model = complemented(kLower, kUpper);
    const Lift lifted = lift(model, kPoint);
    Problem problem = adapt(model, lifted);
    const Reals x{0.7, -0.4, 1.2, 0.3, 0.6};
    expect_jacobian(problem, x);
    expect_hessian(problem, x, 0.5, {0.3, -0.8, 1.7});
    EXPECT_EQ(problem.hessian_pattern().size(), 5);
}

}
