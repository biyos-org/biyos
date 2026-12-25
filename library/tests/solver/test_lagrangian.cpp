#include "adapted.hpp"
#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Evaluation;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Real;
using biyos::solver::nlp::Lagrangian;
using biyos::solver::nlp::Weights;
using biyos::test::shaped;

using Reals = std::vector<Real>;

constexpr std::array kSpare{0.0, 0.0};

Reals weighted(const Model &model, std::span<const Real> x, const Weights &weights)
{
    Env env;
    const Lookup lookup{env.options()};
    Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = biyos::test::adapted(model, evaluation, lookup);
    Lagrangian lagrangian(problem);
    const std::span<const Real> residual = lagrangian.weighted(x, weights);
    return {residual.begin(), residual.end()};
}

Reals residual(const Model &model, std::span<const Real> x, std::span<const Real> rows)
{
    Env env;
    const Lookup lookup{env.options()};
    Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = biyos::test::adapted(model, evaluation, lookup);
    Lagrangian lagrangian(problem);
    const std::span<const Real> values = lagrangian.residual(x, rows);
    return {values.begin(), values.end()};
}

TEST(LagrangianTest, Weighted)
{
    const Model model = biyos::test::quadratic(ObjectiveSense::Minimize);
    const std::array x{1.0, 2.0, 1.0, 3.0};
    const std::array rows{0.5, 2.0};
    EXPECT_EQ(weighted(model, x, {.objective = 1.0, .rows = kSpare}), (Reals{-1.0, 6.0, 1.0, 2.0}));
    EXPECT_EQ(weighted(model, x, {.objective = 2.0, .rows = kSpare}),
              (Reals{-2.0, 12.0, 2.0, 4.0}));
    EXPECT_EQ(weighted(model, x, {.objective = 1.0, .rows = rows}), (Reals{-3.5, 6.0, 1.0, 3.5}));
    EXPECT_EQ(weighted(model, x, {.objective = 0.0, .rows = rows}), (Reals{-2.5, 0.0, 0.0, 1.5}));
}

TEST(LagrangianTest, Jacobian)
{
    Env env;
    const Lookup lookup{env.options()};
    const Model model = biyos::test::quadratic(ObjectiveSense::Minimize);
    Evaluation evaluation(model, env.stream(), env.pool());
    biyos::solver::nlp::Problem problem = biyos::test::adapted(model, evaluation, lookup);
    Lagrangian lagrangian(problem);
    const std::array x{1.0, 2.0, 1.0, 3.0};
    Reals expected(lagrangian.jacobian().size());
    problem.jacobian(x, expected);
    for (const Real multiplier : {0.0, 2.0})
    {
        lagrangian.residual(x, std::array{0.5, multiplier});
        EXPECT_EQ(Reals(lagrangian.jacobian().begin(), lagrangian.jacobian().end()), expected);
    }
}

TEST(LagrangianTest, Undefined)
{
    for (const Real pole : {-0.25, 0.0})
    {
        SCOPED_TRACE(pole);
        const std::array x{pole};
        const std::array zero{0.0};
        const Model free = shaped(BIYOS_OP_SQRT, pole, kInfinity);
        EXPECT_EQ(residual(free, x, zero), Reals{1.0});
        EXPECT_FALSE(std::isfinite(residual(free, x, std::array{1.0}).front()));
        const Model bounded = shaped(BIYOS_OP_SQRT, pole, 1.0);
        EXPECT_FALSE(std::isfinite(residual(bounded, x, zero).front()));
    }
}

TEST(LagrangianTest, Silent)
{
    const std::array x{biyos::test::kDistant};
    const std::array rows{0.0, 2.0};
    EXPECT_EQ(weighted(biyos::test::steep(0), x, {.objective = 0.0, .rows = rows}), (Reals{-2.0}));
}

}
