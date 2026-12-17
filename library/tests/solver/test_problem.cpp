#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "solver/nlp/problem.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::solver::nlp::multiplier_starts_of;
using biyos::solver::nlp::Problem;
using biyos::solver::nlp::starts_of;
using biyos::test::add_objective;
using biyos::test::continuous;
using biyos::test::failure;
using biyos::test::infeasible;
using biyos::test::kEdge;
using biyos::test::overflowing;
using biyos::test::quadratic;

using Reals = std::vector<Real>;

constexpr Real kStep = 1e-6;
constexpr Real kDifference = 1e-6;
const Reals kPoint{0.7, 1.3, 1.0, -0.4};

Reals moved(const Reals &x, std::size_t j, Real step)
{
    Reals y = x;
    y[j] += step;
    return y;
}

Reals gradient_of(Problem &problem, const Reals &x)
{
    Reals g(x.size());
    problem.gradient(x, g);
    return g;
}

Reals rows_of(Problem &problem, const Reals &x)
{
    Reals values(static_cast<std::size_t>(problem.shape().rows));
    problem.rows(x, values);
    return values;
}

Reals lagrangian_of(Problem &problem, const Reals &x, Real weight, const Reals &weights)
{
    Reals jacobian(static_cast<std::size_t>(problem.jacobian_pattern().entries()));
    problem.jacobian(x, jacobian);
    Reals product(x.size());
    biyos::linalg::multiply_transposed(problem.jacobian_pattern(), jacobian, weights, product);
    const Reals g = gradient_of(problem, x);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        product[j] += weight * g[j];
    }
    return product;
}

void expect_gradient(Problem &problem, const Reals &x)
{
    const Reals g = gradient_of(problem, x);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Real ahead = problem.objective(moved(x, j, kStep));
        const Real behind = problem.objective(moved(x, j, -kStep));
        EXPECT_NEAR(g[j], (ahead - behind) / (2.0 * kStep), kDifference) << "variable " << j;
    }
}

void expect_jacobian(Problem &problem, const Reals &x)
{
    const biyos::linalg::Columns &pattern = problem.jacobian_pattern();
    Reals values(static_cast<std::size_t>(pattern.entries()));
    problem.jacobian(x, values);
    for (Index j = 0; j < pattern.width(); ++j)
    {
        const auto at = static_cast<std::size_t>(j);
        const Reals ahead = rows_of(problem, moved(x, at, kStep));
        const Reals behind = rows_of(problem, moved(x, at, -kStep));
        for (Offset p = pattern.starts()[at]; p < pattern.starts()[at + 1]; ++p)
        {
            const auto row = static_cast<std::size_t>(pattern.rows()[static_cast<std::size_t>(p)]);
            const Real difference = (ahead[row] - behind[row]) / (2.0 * kStep);
            EXPECT_NEAR(values[static_cast<std::size_t>(p)], difference, kDifference)
                << "row " << row << " column " << j;
        }
    }
}

void expect_hessian(Problem &problem, const Reals &x, Real weight, const Reals &weights)
{
    const biyos::linalg::Pattern &pattern = problem.hessian_pattern();
    Reals values(static_cast<std::size_t>(pattern.entries()));
    problem.hessian(x, weight, weights, values);
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const auto at = static_cast<std::size_t>(j);
        const Reals ahead = lagrangian_of(problem, moved(x, at, kStep), weight, weights);
        const Reals behind = lagrangian_of(problem, moved(x, at, -kStep), weight, weights);
        for (Offset p = pattern.starts()[at]; p < pattern.starts()[at + 1]; ++p)
        {
            const auto row = static_cast<std::size_t>(pattern.rows()[static_cast<std::size_t>(p)]);
            const Real difference = (ahead[row] - behind[row]) / (2.0 * kStep);
            EXPECT_NEAR(values[static_cast<std::size_t>(p)], difference, kDifference)
                << "row " << row << " column " << j;
        }
    }
}

void expect_derivatives(Problem &problem, const Reals &x, const Reals &weights)
{
    expect_gradient(problem, x);
    expect_jacobian(problem, x);
    expect_hessian(problem, x, 0.5, weights);
}

Model shared()
{
    Model model = biyos::test::exponential();
    model.add_constraints(std::array{
        biyos::Constraint{.function = 0, .lower = -kInfinity, .upper = 10.0},
        biyos::Constraint{.function = 1, .lower = -1.0, .upper = 1.0},
    });
    return model;
}

Model bilinear()
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 0, .column = 1, .coefficient = 1.0}, {.row = 1, .column = 2, .coefficient = 2.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

class ProblemTest : public ::testing::Test
{
  protected:
    Problem adapt(const Model &model)
    {
        evaluation_ = std::make_unique<Evaluation>(model, env.stream(), env.pool());
        return Problem(model, *evaluation_, lookup);
    }

    Env env;
    Lookup lookup{env.options()};

  private:
    std::unique_ptr<Evaluation> evaluation_;
};

TEST_F(ProblemTest, Shape)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    EXPECT_EQ(problem.shape().variables, 4);
    EXPECT_EQ(problem.shape().rows, 2);
    const biyos::ipm::Bounds variables = problem.variable_bounds();
    EXPECT_EQ(Reals(variables.lower.begin(), variables.lower.end()),
              (Reals{-kInfinity, 0.0, 1.0, -5.0}));
    EXPECT_EQ(Reals(variables.upper.begin(), variables.upper.end()),
              (Reals{kInfinity, 5.0, 1.0, 5.0}));
    const biyos::ipm::Bounds rows = problem.row_bounds();
    EXPECT_EQ(Reals(rows.lower.begin(), rows.lower.end()), (Reals{2.0, 1.0}));
    EXPECT_EQ(Reals(rows.upper.begin(), rows.upper.end()), (Reals{2.0, kInfinity}));
    EXPECT_EQ(variables.own.size(), 4U);
    EXPECT_EQ(rows.own.size(), 2U);
}

TEST_F(ProblemTest, OwnTolerance)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{1},
                         std::array{1e-4},
                         std::array{1e-5});
    Problem problem = adapt(model);
    const biyos::Band own = problem.row_bounds().own[1];
    EXPECT_EQ(own.absolute, 1e-4);
    EXPECT_EQ(own.relative, 1e-5);
}

TEST_F(ProblemTest, Starts)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.set_starts(Family::Variable, std::array<Index, 2>{3, 0}, std::array{-2.0, 0.5});
    model.set_multiplier_starts(Family::Constraint, std::array<Index, 1>{1}, std::array{1.5});
    EXPECT_EQ(starts_of(model, Family::Variable), (Reals{0.5, 0.0, 0.0, -2.0}));
    EXPECT_EQ(multiplier_starts_of(model, Family::Constraint), (Reals{0.0, 1.5}));
    model.set_multiplier_starts(Family::Variable, std::array<Index, 1>{2}, std::array{-0.5});
    Problem problem = adapt(model);
    const std::span<const Real> rows = problem.multiplier_starts().rows;
    EXPECT_EQ(Reals(rows.begin(), rows.end()), (Reals{0.0, 1.5}));
    const std::span<const Real> bounds = problem.multiplier_starts().variables;
    EXPECT_EQ(Reals(bounds.begin(), bounds.end()), (Reals{0.0, 0.0, -0.5, 0.0}));
}

TEST_F(ProblemTest, Patterns)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const biyos::linalg::Columns &jacobian = problem.jacobian_pattern();
    EXPECT_EQ(jacobian.height(), 2);
    EXPECT_EQ(std::vector<Offset>(jacobian.starts().begin(), jacobian.starts().end()),
              (std::vector<Offset>{0, 2, 2, 2, 4}));
    EXPECT_EQ(std::vector<Index>(jacobian.rows().begin(), jacobian.rows().end()),
              (std::vector<Index>{0, 1, 0, 1}));
    const biyos::linalg::Pattern &hessian = problem.hessian_pattern();
    EXPECT_EQ(std::vector<Offset>(hessian.starts().begin(), hessian.starts().end()),
              (std::vector<Offset>{0, 2, 3, 4, 5}));
    EXPECT_EQ(std::vector<Index>(hessian.rows().begin(), hessian.rows().end()),
              (std::vector<Index>{0, 2, 1, 2, 3}));
}

TEST_F(ProblemTest, Linear)
{
    const Model curved = quadratic(ObjectiveSense::Minimize);
    EXPECT_FALSE(adapt(curved).linear());
    const Model flat = infeasible();
    EXPECT_TRUE(adapt(flat).linear());
}

TEST_F(ProblemTest, Bilinear)
{
    const Model model = bilinear();
    Problem problem = adapt(model);
    const biyos::linalg::Pattern &hessian = problem.hessian_pattern();
    EXPECT_EQ(std::vector<Offset>(hessian.starts().begin(), hessian.starts().end()),
              (std::vector<Offset>{0, 2, 4, 5}));
    EXPECT_EQ(std::vector<Index>(hessian.rows().begin(), hessian.rows().end()),
              (std::vector<Index>{0, 1, 1, 2, 2}));
    expect_hessian(problem, {0.7, 1.3, -0.4}, 0.5, {});
}

TEST_F(ProblemTest, Values)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const Reals x{1.5, 0.0, 1.0, 0.5};
    Reals rows(2);
    EXPECT_NEAR(problem.trial(x, rows), 5.0, 1e-12);
    EXPECT_EQ(rows, (Reals{2.0, 1.0}));
    EXPECT_NEAR(problem.objective(x), 5.0, 1e-12);
    EXPECT_EQ(rows_of(problem, x), (Reals{2.0, 1.0}));
    EXPECT_EQ(gradient_of(problem, x), (Reals{0.0, 2.0, 1.5, -3.0}));
}

TEST_F(ProblemTest, Maximize)
{
    const Model least = quadratic(ObjectiveSense::Minimize);
    const Model most = quadratic(ObjectiveSense::Maximize);
    Problem minimized = adapt(least);
    const Real objective = minimized.objective(kPoint);
    const Reals gradient = gradient_of(minimized, kPoint);
    Problem maximized = adapt(most);
    EXPECT_EQ(minimized.sense(), 1.0);
    EXPECT_EQ(maximized.sense(), -1.0);
    EXPECT_NEAR(maximized.objective(kPoint), objective, 1e-12);
    const Reals found = gradient_of(maximized, kPoint);
    for (std::size_t j = 0; j < found.size(); ++j)
    {
        EXPECT_NEAR(found[j], gradient[j], 1e-12) << "variable " << j;
    }
    expect_derivatives(maximized, kPoint, {0.3, -0.8});
}

TEST_F(ProblemTest, NoObjective)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.delete_objectives(std::array<Index, 1>{0});
    Problem problem = adapt(model);
    EXPECT_EQ(problem.objective(kPoint), 0.0);
    EXPECT_EQ(gradient_of(problem, kPoint), Reals(4, 0.0));
    expect_hessian(problem, kPoint, 1.0, {0.3, -0.8});
}

TEST_F(ProblemTest, Quadratic)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    expect_derivatives(problem, kPoint, {0.3, -0.8});
}

TEST_F(ProblemTest, Exponential)
{
    const Model model = biyos::test::exponential();
    Problem problem = adapt(model);
    expect_derivatives(problem, {0.9, -0.3}, {0.4, 1.7});
}

TEST_F(ProblemTest, Trial)
{
    Index evaluations = 0;
    const Model model = overflowing(&evaluations);
    Problem problem = adapt(model);
    const Reals x{0.0};
    EXPECT_EQ(problem.trial(x, {}), 1.0);
    const Index evaluated = evaluations;
    EXPECT_EQ(problem.objective(x), 1.0);
    EXPECT_EQ(evaluations, evaluated);
}

TEST_F(ProblemTest, NonfiniteTrial)
{
    const Model model = overflowing();
    Problem problem = adapt(model);
    const Reals x{2.0 * kEdge};
    EXPECT_EQ(problem.trial(x, {}), kInfinity);
    EXPECT_EQ(failure([&] { problem.objective(x); }, ErrorKind::Callback),
              "callback: callback 0: check 'finite output' failed: function output 0 is inf");
}

TEST_F(ProblemTest, SharedFunctions)
{
    const Model model = shared();
    Problem problem = adapt(model);
    EXPECT_EQ(problem.shape().rows, 4);
    expect_derivatives(problem, {0.9, -0.3}, {0.4, 1.7, -0.6, 2.1});
}

}
