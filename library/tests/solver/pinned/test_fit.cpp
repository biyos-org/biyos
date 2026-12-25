#include "adapted.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "equilibrium.hpp"
#include "expr/analysis/intervals/rounding.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/fit.hpp"
#include "solver/nlp/build/problem.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Evaluation;
using biyos::Fit;
using biyos::Index;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Lookup;
using biyos::Model;
using biyos::Real;
using biyos::shifted;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::fit_of;
using biyos::solver::nlp::Problem;
using biyos::test::adapted;
using biyos::test::add_row;
using biyos::test::chained;
using biyos::test::continuous;
using biyos::test::covered;
using biyos::test::model_of;
using biyos::test::Row;
using biyos::test::separable;
using biyos::test::shaped;
using biyos::test::weighing;

constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kSlope = 1e-4;
constexpr Real kMiss = 5e-7;
constexpr Variable kCount{.kind = VariableKind::Integer, .lower = 0.0, .upper = 10.0};
constexpr Variable kSigned{.kind = VariableKind::Integer, .lower = -kInfinity, .upper = kInfinity};
const Variable kShare = continuous(0.0, 1.5);

Fit fit_at(const Model &model, const std::vector<Real> &x)
{
    Env env;
    const Lookup lookup(env.options());
    Evaluation evaluation(model, env.stream(), env.pool());
    const Problem problem = adapted(model, evaluation, lookup);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    return fit_of(problem, model, x, Tolerances(lookup), timing);
}

Fit fit_at(const std::vector<Variable> &columns,
           const std::vector<Row> &rows,
           const std::vector<Real> &x)
{
    return fit_at(model_of({.variables = columns, .rows = rows}), x);
}

Model whole(Model model)
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        model.set_variables(std::array{j}, std::array{kSigned});
    }
    return model;
}

}

TEST(FitTest, Short)
{
    const Real side = 3.0 * kSlope;
    EXPECT_EQ(fit_at({kCount}, {weighing({kSlope}, -kInfinity, side - kMiss)}, {3.0}),
              Fit::Tolerance);
    EXPECT_EQ(fit_at({kCount}, {weighing({kSlope}, -kInfinity, side + kMiss)}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({kSlope}, side + kMiss, kInfinity)}, {3.0}),
              Fit::Tolerance);
    EXPECT_EQ(fit_at({kCount}, {weighing({kSlope}, side - kMiss, kInfinity)}, {3.0}), Fit::Exact);
}

TEST(FitTest, Tight)
{
    const std::vector<Variable> columns{kCount, kCount};
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, -kInfinity, 3.0)}, {1.0, 2.0}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 3.0, 3.0)}, {1.0, 2.0}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 3.0, 3.0)}, {1.0, 1.0}), Fit::Tolerance);
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 3.0, 3.0)}, {2.0, 2.0}), Fit::Tolerance);
}

TEST(FitTest, Typed)
{
    const Real computed = 0.1 * 3.0;
    EXPECT_EQ(fit_at({kCount}, {weighing({0.3}, computed, kInfinity)}, {1.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({computed}, -kInfinity, 0.3)}, {1.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({0.1}, -kInfinity, 0.3)}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kSigned}, {weighing({0.1}, -0.3, kInfinity)}, {-3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({0.3}, computed, 0.3)}, {1.0}), Fit::Exact);
}

TEST(FitTest, Steps)
{
    const auto fit_below = [](int steps)
    { return fit_at({kCount}, {weighing({0.3}, -kInfinity, shifted(0.3, -steps))}, {1.0}); };
    EXPECT_EQ(fit_below(1), Fit::Exact);
    EXPECT_EQ(fit_below(2), Fit::None);
    EXPECT_EQ(fit_below(3), Fit::Tolerance);
}

TEST(FitTest, ConstantUnit)
{
    const auto fit_below = [](int steps)
    {
        Row row = weighing({-shifted(1.0, -steps)}, -kInfinity, 0.0);
        row.function.constant = 1.0;
        return fit_at({kCount}, {row}, {1.0});
    };
    EXPECT_EQ(fit_below(1), Fit::Exact);
    EXPECT_EQ(fit_below(2), Fit::None);
}

TEST(FitTest, QuadraticUnit)
{
    const auto fit_below = [](int steps)
    {
        Row row{.function = {}, .lower = -kInfinity, .upper = 0.0};
        row.function.constant = -shifted(6.0, -steps);
        row.function.quadratic = {{.row = 1, .column = 0, .coefficient = 1.0}};
        return fit_at({kCount, kCount}, {row}, {2.0, 3.0});
    };
    EXPECT_EQ(fit_below(1), Fit::Exact);
    EXPECT_EQ(fit_below(2), Fit::None);
}

TEST(FitTest, Movable)
{
    const std::vector<Variable> columns{kCount, kShare};
    const Real near = 1.0 - 1e-9;
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 2.0, kInfinity)}, {1.0, near}), Fit::None);
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 2.0, kInfinity)}, {1.0, 1.0}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {weighing({1.0, 1.0}, 2.5 + kMiss, kInfinity)}, {1.0, 1.5}),
              Fit::Tolerance);
}

TEST(FitTest, Column)
{
    const Variable below{.kind = VariableKind::Integer, .lower = 0.0, .upper = shifted(3.0, -1)};
    const Variable above{.kind = VariableKind::Integer, .lower = shifted(3.0, 1), .upper = 10.0};
    const Variable fixed{.kind = VariableKind::Integer, .lower = 3.0, .upper = 3.0};
    const Variable off{.kind = VariableKind::Integer, .lower = 3.0 + kMiss, .upper = 3.0 + kMiss};
    EXPECT_EQ(fit_at({below}, {}, {3.0}), Fit::Tolerance);
    EXPECT_EQ(fit_at({above}, {}, {3.0}), Fit::Tolerance);
    EXPECT_EQ(fit_at({fixed}, {}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({off}, {}, {3.0}), Fit::Tolerance);
}

TEST(FitTest, Whole)
{
    EXPECT_EQ(fit_at({kCount}, {}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {}, {-0.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {}, {3.0 - 1e-9}), Fit::None);
    EXPECT_EQ(fit_at({kCount}, {weighing({1.0}, 3.5, kInfinity)}, {3.0 - 1e-9}), Fit::Tolerance);
    EXPECT_EQ(fit_at({kCount}, {weighing({1.0}, 5.0, kInfinity)}, {2.5}), Fit::None);
}

TEST(FitTest, Share)
{
    const std::vector<Variable> columns{kCount, continuous(-0.3, 0.3)};
    EXPECT_EQ(fit_at(columns, {}, {1.0, 0.3}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {}, {1.0, shifted(0.3, 1)}), Fit::None);
    EXPECT_EQ(fit_at(columns, {}, {1.0, shifted(-0.3, -1)}), Fit::None);
    EXPECT_EQ(fit_at(columns, {}, {1.0, kNaN}), Fit::None);
    const auto fit_past = [&columns](int steps)
    {
        const Real side = shifted(0.3, steps);
        const Fit upper = fit_at(columns, {weighing({0.0, 1.0}, side, kInfinity)}, {1.0, 0.3});
        const Fit lower = fit_at(columns, {weighing({0.0, 1.0}, -kInfinity, -side)}, {1.0, -0.3});
        EXPECT_EQ(upper, lower);
        return upper;
    };
    EXPECT_EQ(fit_past(4), Fit::None);
    EXPECT_EQ(fit_past(5), Fit::Tolerance);
}

TEST(FitTest, Crossed)
{
    const std::vector<Variable> columns{kCount, kShare};
    const auto fit_between = [&columns](Real lower)
    { return fit_at(columns, {weighing({1.0, 1.0}, lower, 2.0)}, {1.0, 1.0}); };
    EXPECT_EQ(fit_between(2.0), Fit::Exact);
    EXPECT_EQ(fit_between(shifted(2.0, 1)), Fit::Exact);
    EXPECT_EQ(fit_between(shifted(2.0, 2)), Fit::None);
    EXPECT_EQ(fit_between(shifted(2.0, 3)), Fit::Tolerance);
    EXPECT_EQ(fit_between(2.0 + kMiss), Fit::Tolerance);
}

TEST(FitTest, Cancelled)
{
    const Row apart = weighing({0.1, -0.1}, 1e-12, -1e-12);
    EXPECT_EQ(fit_at({kSigned, kSigned}, {apart}, {1e6, 1e6}), Fit::Tolerance);
    const Row equal = weighing({0.1, -0.1}, 1e-12, 1e-12);
    EXPECT_EQ(fit_at({kSigned, kSigned}, {equal}, {1e6, 1e6}), Fit::Exact);
}

TEST(FitTest, Free)
{
    const Row open = weighing({1.0}, -kInfinity, kInfinity);
    EXPECT_EQ(fit_at({kCount}, {open}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({kLargest}, -kInfinity, kInfinity)}, {3.0}), Fit::Exact);
}

TEST(FitTest, Overflow)
{
    EXPECT_EQ(fit_at({kCount}, {weighing({kLargest}, kLargest, kInfinity)}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {weighing({kLargest}, -kInfinity, 1.0)}, {3.0}), Fit::Tolerance);
    const Row lost = weighing({kLargest, -kLargest}, 0.0, 0.0);
    EXPECT_EQ(fit_at({kCount, kCount}, {lost}, {3.0, 3.0}), Fit::None);
}

TEST(FitTest, Constant)
{
    const Row met{.function = {.constant = 0.1}, .lower = 0.1, .upper = 0.1};
    const Row missed{.function = {.constant = 1.0}, .lower = -kInfinity, .upper = 1.0 - kMiss};
    EXPECT_EQ(fit_at({kCount}, {met}, {3.0}), Fit::Exact);
    EXPECT_EQ(fit_at({kCount}, {missed}, {3.0}), Fit::Tolerance);
}

TEST(FitTest, Quadratic)
{
    const std::vector<Variable> columns{kCount, kCount};
    const Row disc{.function = separable({1.0, 0.0}, {1.0, 1.0}), .lower = 15.0, .upper = 15.0};
    EXPECT_EQ(fit_at(columns, {disc}, {2.0, 3.0}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {disc}, {3.0, 2.0}), Fit::Tolerance);
    const Row product{.function = {.quadratic = {{.row = 1, .column = 0, .coefficient = 0.1}}},
                      .lower = 0.6,
                      .upper = 0.6};
    EXPECT_EQ(fit_at(columns, {product}, {2.0, 3.0}), Fit::Exact);
    EXPECT_EQ(fit_at(columns, {product}, {2.0, 2.0}), Fit::Tolerance);
}

TEST(FitTest, Expression)
{
    const Real level = std::log(3.0);
    const auto fit_below = [](Real side)
    { return fit_at(whole(shaped(BIYOS_OP_LOG, 3.0, side)), {3.0}); };
    EXPECT_EQ(fit_below(level + kMiss), Fit::Exact);
    EXPECT_EQ(fit_below(level), Fit::None);
    EXPECT_EQ(fit_below(level - kMiss), Fit::Tolerance);
}

TEST(FitTest, Undefined)
{
    const auto fit_through = [](const std::vector<int> &operations, Real factor, Real upper)
    { return fit_at(whole(chained(operations, factor, 1.0, upper)), {1.0}); };
    const std::vector<int> angle{BIYOS_OP_COSH, BIYOS_OP_ACOS};
    const std::vector<int> grown{BIYOS_OP_EXP, BIYOS_OP_ACOS};
    const std::vector<int> root{BIYOS_OP_EXP, BIYOS_OP_NEG, BIYOS_OP_SQRT};
    EXPECT_EQ(fit_through(angle, 1e-9, 5.0), Fit::None);
    EXPECT_EQ(fit_through(grown, 1e-17, 5.0), Fit::None);
    EXPECT_EQ(fit_through(root, -800.0, 5.0), Fit::None);
    EXPECT_EQ(fit_through(grown, -1.0, 5.0), Fit::Exact);
    EXPECT_EQ(fit_through(angle, 1e-9, kInfinity), Fit::Exact);
}

TEST(FitTest, Callback)
{
    EXPECT_EQ(fit_at(whole(covered(kInfinity)), {1.0}), Fit::Exact);
    EXPECT_EQ(fit_at(whole(covered(1e9)), {1.0}), Fit::None);
    EXPECT_EQ(fit_at(whole(covered(-1.0)), {1.0}), Fit::None);
}
