#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/start/push.hpp"
#include "ipm/utils/multipliers.hpp"
#include "linalg/factor/factor.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Correction;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::Multipliers;
using biyos::ipm::Push;
using biyos::ipm::Values;
using biyos::linalg::LinearSolver;
using biyos::test::Bound;
using biyos::test::equality;
using biyos::test::Quadratic;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kAccuracy = 1e-12;
constexpr Real kEntry = 5.0;

struct Point
{
    Reals x;
    Reals lambda;
    Real w = 1.0;
};

Quadratic bounded()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0, 0.0}, .quadratic = {}}, variables, rows};
}

class MultipliersTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Reals estimate(Quadratic &model, const Point &point)
    {
        const Lookup lookup(options);
        Form form = Form::build(model, lookup, timing);
        const Blocks blocks(form);
        Iterate iterate(form.counts(), blocks.size());
        Values values = form.values();
        const auto solver = env.registry().select<LinearSolver>(lookup);
        const auto kkt = env.registry().select<Kkt>(lookup);
        const auto correction = env.registry().select<Correction>(lookup);
        correction->prepare(solver->capabilities(), kkt->definite());
        kkt->prepare(form, blocks, *solver, timing);
        push.point(form, point.x, iterate, timing);
        form.evaluate(iterate.x, values, timing);
        push.complete(form, values, iterate, timing);
        std::ranges::copy(point.lambda, iterate.lambda.begin());
        std::ranges::fill(iterate.w, point.w);
        Multipliers multipliers(form, blocks, *kkt, *correction);
        multipliers.estimate(values, iterate, timing);
        return iterate.lambda;
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Push push;
};

}

TEST_F(MultipliersTest, Replaced)
{
    Quadratic model = equality();
    const Reals lambda = estimate(model, {.x = {1.0, 1.0}, .lambda = {kEntry}});
    ASSERT_EQ(lambda.size(), 1U);
    EXPECT_NEAR(lambda[0], 1.0, kAccuracy);
}

TEST_F(MultipliersTest, Kept)
{
    const Real far = 2.0 * Multipliers::kLargest;
    Quadratic model = equality();
    EXPECT_EQ(estimate(model, {.x = {far, far}, .lambda = {kEntry}}), Reals{kEntry});
}

TEST_F(MultipliersTest, Bounds)
{
    Quadratic model = bounded();
    const Reals lambda = estimate(model, {.x = {0.5, 0.5}, .lambda = {kEntry}, .w = 3.0});
    ASSERT_EQ(lambda.size(), 1U);
    EXPECT_NEAR(lambda[0], -1.0, kAccuracy);
}
