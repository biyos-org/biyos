#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/bricks.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/pairs.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Pairing;
using biyos::ipm::Problem;
using biyos::test::boxed;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::failure;
using biyos::test::linear;
using biyos::test::pinned;
using biyos::test::Quadratic;
using biyos::test::registered;

using Pairs = std::vector<biyos::ipm::Pair>;

std::unique_ptr<Env> ipm_env()
{
    auto env = std::make_unique<Env>();
    biyos::ipm::add_bricks(env->registry());
    return env;
}

std::vector<Real> held(std::span<const Real> values)
{
    return {values.begin(), values.end()};
}

class PairingTest : public Contract<Pairing, ipm_env>
{
  protected:
    Problem &decorated(Problem &inner, const Pairs &pairs)
    {
        const Lookup lookup(env_->options());
        return brick_->prepare(inner, pairs, Tolerances(lookup), {env_->stream(), tree_});
    }

    std::string refused(const Pairs &pairs, Quadratic inner = linear())
    {
        return failure([&] { decorated(inner, pairs); });
    }

    std::unique_ptr<Pairing> brick_ = made();
    TimingTree tree_;
};

}

TEST_P(PairingTest, Bounds)
{
    Quadratic inner = boxed();
    const Index last = inner.shape().variables - 1;
    const Problem &problem = decorated(inner, {{.p = {.variable = 0}, .q = {.variable = last}}});
    EXPECT_EQ(problem.shape().variables, inner.shape().variables);
    EXPECT_EQ(held(problem.variable_bounds().lower), held(inner.variable_bounds().lower));
    EXPECT_EQ(held(problem.variable_bounds().upper), held(inner.variable_bounds().upper));
}

TEST_P(PairingTest, Curved)
{
    Quadratic inner = linear();
    EXPECT_TRUE(decorated(inner, {}).linear());
    EXPECT_FALSE(decorated(inner, {{.p = {.variable = 0}, .q = {.variable = 1}}}).linear());
}

TEST_P(PairingTest, Unpaired)
{
    Quadratic inner = boxed();
    Problem &problem = decorated(inner, {});
    const std::vector<Real> x(to_size(inner.shape().variables), 0.25);
    const std::vector<Real> weights(to_size(inner.shape().rows), 2.0);
    std::vector<Real> gradient(x.size());
    std::vector<Real> expected(x.size());
    problem.gradient(x, gradient);
    inner.gradient(x, expected);
    EXPECT_EQ(gradient, expected);
    EXPECT_EQ(problem.objective(x), inner.objective(x));
    EXPECT_EQ(problem.shape().rows, inner.shape().rows);
    EXPECT_EQ(problem.linear(), inner.linear());
    EXPECT_EQ(problem.affine(), inner.affine());
    EXPECT_FALSE(problem.reweight({.mu = 1.0}, x));
    std::vector<Real> hessian(to_size(problem.hessian_pattern().entries()));
    std::vector<Real> bare(to_size(inner.hessian_pattern().entries()));
    problem.hessian(x, 1.0, weights, hessian);
    inner.hessian(x, 1.0, weights, bare);
    EXPECT_EQ(hessian, bare);
}

TEST_P(PairingTest, Range)
{
    EXPECT_EQ(refused({{.p = {.variable = 3}, .q = {.variable = 1}}}),
              "internal error: pair 0: variable 3 out of range for 3 variables");
    EXPECT_EQ(refused({{.p = {.variable = 0}, .q = {.variable = -1}}}),
              "internal error: pair 0: variable -1 out of range for 3 variables");
}

TEST_P(PairingTest, Alone)
{
    EXPECT_EQ(refused({{.p = {.variable = 0}, .q = {.variable = 1}},
                       {.p = {.variable = 1}, .q = {.variable = 1, .sign = -1.0}}}),
              "internal error: pair 1: variable 1 is on both sides");
}

TEST_P(PairingTest, Sign)
{
    EXPECT_EQ(refused({{.p = {.variable = 0, .sign = 0.5}, .q = {.variable = 1}}}),
              "internal error: pair 0: sign 0.5 is not 1 or -1");
}

TEST_P(PairingTest, Unbounded)
{
    EXPECT_EQ(refused({{.p = {.variable = 0}, .q = {.variable = 1, .bound = -kInfinity}}}),
              "internal error: pair 0: bound -inf is not finite");
}

TEST_P(PairingTest, Fixed)
{
    EXPECT_EQ(refused({{.p = {.variable = 1, .bound = 1.5}, .q = {.variable = 0}}}, pinned(1.5)),
              "internal error: pair 0: variable 1 is fixed");
    EXPECT_EQ(refused({{.p = {.variable = 0}, .q = {.variable = 1, .bound = 1.5}}}, pinned(1.5)),
              "internal error: pair 0: variable 1 is fixed");
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         PairingTest,
                         testing::ValuesIn(registered<Pairing, ipm_env>()),
                         brick_name);
