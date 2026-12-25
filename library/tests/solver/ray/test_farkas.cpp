#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/options.hpp"
#include "equilibrium.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Env;
using biyos::identical;
using biyos::is_zero;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Option;
using biyos::Real;
using biyos::ResultStatus;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::to_size;
using biyos::Variable;
using biyos::solver::Point;
using biyos::solver::Result;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::Row;
using biyos::test::weighted;

constexpr Real kTolerance = 1e-8;
constexpr Real kMargin = 1.0 + 1e-6;

struct Side
{
    Real multiplier;
    Real lower;
    Real upper;
};

Real allowance(Real bound)
{
    return kTolerance * (std::max)(1.0, std::abs(bound));
}

Real support_of(const Side &side)
{
    if (is_zero(side.multiplier))
    {
        return 0.0;
    }
    const Real bound = side.multiplier > 0.0 ? side.lower : side.upper;
    return side.multiplier * bound - std::abs(side.multiplier) * allowance(bound);
}

Side side_of(const Variable &variable, Real multiplier)
{
    const Real bound = multiplier > 0.0 ? variable.lower : variable.upper;
    return {.multiplier = bounded(bound) ? multiplier : 0.0,
            .lower = variable.lower,
            .upper = variable.upper};
}

class Farkas
{
  public:
    Farkas(const Equilibrium &problem, const Point &point) : gradient_(point.x.size())
    {
        for (std::size_t i = 0; i < problem.rows.size(); ++i)
        {
            add(problem.rows[i], point.rows[i]);
        }
        for (std::size_t j = 0; j < problem.variables.size(); ++j)
        {
            const Variable &variable = problem.variables[j];
            if (identical(variable.lower, variable.upper))
            {
                support_ += point.bounds[j] * variable.lower;
                continue;
            }
            const Side side = side_of(variable, point.bounds[j]);
            charge(side);
            residual_ = (std::max)(residual_, std::abs(gradient_[j] + side.multiplier));
            extent_ += std::abs(point.x[j]);
        }
    }

    Real support() const { return support_; }
    Real ratio() const
    {
        const Real distance = residual_ * (std::max)(1.0, extent_) / support_;
        return (std::max)(distance, residual_ / (coefficient_ * largest_));
    }

  private:
    void charge(const Side &side)
    {
        support_ += support_of(side);
        largest_ = (std::max)(largest_, std::abs(side.multiplier));
    }

    void add(const Row &row, Real multiplier)
    {
        charge({.multiplier = multiplier, .lower = row.lower, .upper = row.upper});
        for (const LinearTerm &term : row.function.linear)
        {
            gradient_[to_size(term.variable)] += multiplier * term.coefficient;
            coefficient_ = (std::max)(coefficient_, std::abs(term.coefficient));
        }
    }

    std::vector<Real> gradient_;
    Real support_ = 0.0;
    Real residual_ = 0.0;
    Real extent_ = 0.0;
    Real largest_ = 0.0;
    Real coefficient_ = 1.0;
};

Equilibrium boxed()
{
    return {
        .variables = {continuous(0.0, 4.0), continuous(0.0, 4.0)},
        .rows = {{.function = weighted({-1e-2, -1e-2}), .lower = -4e-2},
                 {.function = weighted({-500.0, -300.0}), .lower = 1000.0}},
    };
}

Equilibrium reduced()
{
    return {
        .variables = {continuous(0.0, kInfinity),
                      continuous(-kInfinity, kInfinity),
                      continuous(2.0, 2.0)},
        .objective = weighted({0.0, 0.0, 5.0}),
        .rows = {{.function = weighted({-1.0, 3.0, 1.0}), .lower = 6.0},
                 {.function = weighted({1.0, 1.0, 1.0}), .lower = -kInfinity, .upper = -6.0},
                 {.function = weighted({1.0, 0.0, 0.0}), .lower = -kInfinity, .upper = 8.0}},
    };
}

Equilibrium held()
{
    Equilibrium problem = reduced();
    problem.variables.back() = continuous(-kInfinity, kInfinity);
    problem.rows.push_back({.function = weighted({0.0, 0.0, 1.0}), .lower = 2.0, .upper = 2.0});
    return problem;
}

class FarkasTest : public testing::TestWithParam<bool>
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.options().set_bool(Option::Presolve, GetParam());
        env.options().set_bool(Option::PropTighten, false);
    }

    void expect_returned(const Equilibrium &problem)
    {
        Session session(env);
        session.change() = model_of(problem);
        const Result result = biyos::solver::solve(session);
        EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(result.dual, ResultStatus::Certificate);
        const Farkas farkas(problem, result.point);
        EXPECT_GT(farkas.support(), 0.0);
        EXPECT_LE(farkas.ratio(), kTolerance * kMargin);
    }

    Env env;
};

}

TEST_P(FarkasTest, Boxed)
{
    expect_returned(boxed());
}

TEST_P(FarkasTest, Reduced)
{
    expect_returned(reduced());
}

TEST_P(FarkasTest, Held)
{
    expect_returned(held());
}

INSTANTIATE_TEST_SUITE_P(Presolve, FarkasTest, testing::Bool());
