#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/recovery.hpp"
#include "ipm/restore/feasibility.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/restore/unrestored.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::ipm::Accepted;
using biyos::ipm::Blocks;
using biyos::ipm::Feasibility;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Goal;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Measures;
using biyos::ipm::Problem;
using biyos::ipm::reached;
using biyos::ipm::Setup;
using biyos::ipm::Trial;
using biyos::ipm::Unrestored;
using biyos::test::Bound;
using biyos::test::circle;
using biyos::test::failure;
using biyos::test::Quadratic;
using biyos::test::Row;

constexpr Real kExact = 1e-12;
constexpr Real kClose = 1e-9;
constexpr Real kStep = 1e-4;
constexpr Real kNear = 1e-6;
constexpr Real kMu = 0.1;
constexpr Real kPinned = 1.0;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Quadratic mixed()
{
    const std::vector<Bound> variables{{.lower = kPinned, .upper = kPinned},
                                       {.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {0.0, 0.0, 1.0},
                      .quadratic = {0.0, 0.0, 1.0, 0.0, 2.0, 0.0, 1.0, 0.0, 0.0}},
         .bound = {.lower = 3.0, .upper = 3.0}},
        {.function = {.linear = {0.0, 1.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return {{.linear = {1.0, 1.0, 1.0}, .quadratic = {}}, variables, rows};
}

struct Gate
{
    bool open = true;
    int augments = 0;
};

class Refused final : public Globalization
{
  public:
    explicit Refused(Gate &gate) : gate_(gate) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths, Real) override { return std::nullopt; }
    bool do_acceptable(const Measures &, Real) const noexcept override { return gate_.open; }
    void do_augment(const Measures &) override { ++gate_.augments; }
    void do_reset() noexcept override {}

    Gate &gate_;
};

std::vector<Real> dense_jacobian(Problem &problem, std::span<const Real> y)
{
    const auto &pattern = problem.jacobian_pattern();
    const std::size_t height = to_size(pattern.height());
    std::vector<Real> values(to_size(pattern.entries()));
    std::vector<Real> dense(height * y.size());
    problem.jacobian(y, values);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        for (Offset k = pattern.starts()[j]; k < pattern.starts()[j + 1]; ++k)
        {
            const std::size_t at = to_size(k);
            dense[to_size(pattern.rows()[at]) * y.size() + j] = values[at];
        }
    }
    return dense;
}

std::vector<Real> lagrangian(Problem &problem,
                             std::span<const Real> y,
                             Real weight,
                             std::span<const Real> lambda)
{
    std::vector<Real> gradient(y.size());
    problem.gradient(y, gradient);
    const std::vector<Real> jacobian = dense_jacobian(problem, y);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        gradient[j] *= weight;
        for (std::size_t i = 0; i < lambda.size(); ++i)
        {
            gradient[j] += lambda[i] * jacobian[i * y.size() + j];
        }
    }
    return gradient;
}

std::vector<Real> shifted(std::span<const Real> y, std::size_t j, Real step)
{
    std::vector<Real> moved(y.begin(), y.end());
    moved[j] += step;
    return moved;
}

class RestorationTest : public testing::Test
{
  protected:
    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(RestorationTest, Unprepared)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    std::vector<Real> x(point.x.size());
    std::vector<Real> s(point.s.size());
    Unrestored none;
    EXPECT_EQ(failure([&] { none.start({.point = point, .residual = {}, .mu = 1.0}, point); }),
              "internal error: restore: start before prepare");
    EXPECT_EQ(failure([&] { none.recover(point, x, s); }),
              "internal error: restore: recover before prepare");
}

TEST_F(RestorationTest, None)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Unrestored none;
    EXPECT_EQ(none.prepare(form, timing), nullptr);
    Iterate point(form.counts(), Blocks(form).size());
    EXPECT_NEAR(none.start({.point = point, .residual = {}, .mu = kMu}, point), kMu, kExact);
}

TEST_F(RestorationTest, Shape)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    EXPECT_EQ(elastic.shape().variables, 6);
    EXPECT_EQ(elastic.shape().rows, 2);
    const auto variables = elastic.variable_bounds();
    EXPECT_EQ(std::vector<Real>(variables.lower.begin(), variables.lower.end()),
              (std::vector<Real>{0.0, -kInfinity, 0.0, 0.0, 0.0, 0.0}));
    EXPECT_EQ(std::vector<Real>(variables.upper.begin(), variables.upper.end()),
              (std::vector<Real>{2.0, kInfinity, kInfinity, kInfinity, kInfinity, kInfinity}));
    EXPECT_EQ(variables.own[5].absolute, 0.0);
    EXPECT_EQ(variables.own[5].relative, 0.0);
    EXPECT_TRUE(std::isnan(variables.own[0].absolute));
    const auto rows = elastic.row_bounds();
    EXPECT_EQ(std::vector<Real>(rows.lower.begin(), rows.lower.end()),
              (std::vector<Real>{3.0, -kInfinity}));
    EXPECT_EQ(std::vector<Real>(rows.upper.begin(), rows.upper.end()),
              (std::vector<Real>{3.0, 1.0}));
    EXPECT_EQ(Form::build(elastic, lookup, timing).counts().slacks, 1);
}

TEST_F(RestorationTest, Derivatives)
{
    constexpr Real kWeight = 2.0;
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    Problem &elastic = *feasibility.prepare(form, timing);
    const Form inner_form = Form::build(elastic, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    point.x = {0.5, -2.0};
    const std::vector<Real> residual{0.2, -0.4};
    const Real mu = feasibility.start({.point = point, .residual = residual, .mu = kMu}, inner);
    EXPECT_NEAR(mu, 0.4, kExact);
    const std::vector<Real> y{0.7, -0.2, 0.3, 0.1, 0.4, 0.2};
    const std::vector<Real> lambda{1.5, -0.5};
    std::vector<Real> gradient(y.size());
    std::vector<Real> rows(2);
    const auto &pattern = elastic.hessian_pattern();
    std::vector<Real> hessian(to_size(pattern.entries()));
    elastic.gradient(y, gradient);
    elastic.rows(y, rows);
    elastic.hessian(y, kWeight, lambda, hessian);
    const std::vector<Real> jacobian = dense_jacobian(elastic, y);
    EXPECT_NEAR(gradient[0], std::sqrt(mu) * (y[0] - 0.5), kNear);
    EXPECT_NEAR(gradient[1], std::sqrt(mu) * 0.25 * (y[1] + 2.0), kNear);
    EXPECT_NEAR(rows[0], 0.49 - 0.4 - 0.3 + 0.4, kNear);
    for (std::size_t j = 0; j < y.size(); ++j)
    {
        const std::vector<Real> ahead = shifted(y, j, kStep);
        const std::vector<Real> behind = shifted(y, j, -kStep);
        const Real slope = (elastic.objective(ahead) - elastic.objective(behind)) / (2.0 * kStep);
        EXPECT_NEAR(slope, gradient[j], kNear);
        std::vector<Real> rows_ahead(2);
        std::vector<Real> rows_behind(2);
        elastic.rows(ahead, rows_ahead);
        elastic.rows(behind, rows_behind);
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const Real change = (rows_ahead[i] - rows_behind[i]) / (2.0 * kStep);
            EXPECT_NEAR(change, jacobian[i * y.size() + j], kNear);
        }
        const std::vector<Real> forward = lagrangian(elastic, ahead, kWeight, lambda);
        const std::vector<Real> backward = lagrangian(elastic, behind, kWeight, lambda);
        for (Offset k = pattern.starts()[j]; k < pattern.starts()[j + 1]; ++k)
        {
            const std::size_t i = to_size(pattern.rows()[to_size(k)]);
            const Real change = (forward[i] - backward[i]) / (2.0 * kStep);
            EXPECT_NEAR(change, hessian[to_size(k)], kNear);
        }
    }
}

TEST_F(RestorationTest, Start)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    const Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    point.x = {-1.0, 0.3};
    point.s = {5.0};
    point.w = {2000.0, 3.0, 4.0};
    inner.lambda = {9.0, 9.0};
    for (const auto &[residual, expected] : {std::pair{std::vector<Real>{0.5, -0.5}, 0.5},
                                             std::pair{std::vector<Real>{1e-5, 0.0}, kMu}})
    {
        const Real mu = feasibility.start({.point = point, .residual = residual, .mu = kMu}, inner);
        EXPECT_NEAR(mu, expected, kExact);
        EXPECT_GT(inner.x[0], form.relaxed().x.lower[0]);
        EXPECT_LT(inner.x[0], 0.0);
        EXPECT_NEAR(inner.x[1], 0.3, kNear);
        EXPECT_GT(inner.s[0], 1.0);
        EXPECT_LT(inner.s[0], form.relaxed().s.upper[0]);
        EXPECT_EQ(inner.lambda, (std::vector<Real>{0.0, 0.0}));
        EXPECT_NEAR(inner.w[0], Feasibility::kPenalty, kNear);
        EXPECT_NEAR(inner.w[5], 3.0, kNear);
        EXPECT_NEAR(inner.w[6], 4.0, kNear);
        for (std::size_t i = 0; i < residual.size(); ++i)
        {
            const Real p = inner.x[2 + i];
            const Real n = inner.x[4 + i];
            EXPECT_GT(p, 0.0);
            EXPECT_GT(n, 0.0);
            EXPECT_NEAR(p - n, residual[i], kExact);
            EXPECT_NEAR(inner.w[1 + i] * p, mu, kExact);
            EXPECT_NEAR(inner.w[3 + i] * n, mu, kExact);
            EXPECT_NEAR(mu / p + mu / n, 2.0 * Feasibility::kPenalty, kClose);
        }
    }
}

TEST_F(RestorationTest, Mapped)
{
    Quadratic problem = mixed();
    Form form = Form::build(problem, lookup, timing);
    Feasibility feasibility;
    const Form inner_form = Form::build(*feasibility.prepare(form, timing), lookup, timing);
    Iterate inner(inner_form.counts(), Blocks(inner_form).size());
    inner.x = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    inner.s = {7.0};
    std::vector<Real> x(2);
    std::vector<Real> s(1);
    feasibility.recover(inner, x, s);
    EXPECT_EQ(x, (std::vector<Real>{1.0, 2.0}));
    EXPECT_EQ(s, (std::vector<Real>{7.0}));
}

TEST(RecoveryTest, Reached)
{
    Gate gate;
    Refused globalization(gate);
    globalization.prepare({});
    const Goal goal{.globalization = globalization, .theta = 1.0, .mu = kMu};
    EXPECT_TRUE(reached({.theta = 0.9, .objective = 1.0, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.95, .objective = 1.0, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.5, .objective = kNan, .barrier = 1.0}, goal));
    EXPECT_FALSE(reached({.theta = 0.5, .objective = 1.0, .barrier = kInfinity}, goal));
    gate.open = false;
    EXPECT_FALSE(reached({.theta = 0.5, .objective = 1.0, .barrier = 1.0}, goal));
}
