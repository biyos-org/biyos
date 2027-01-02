#include "bound.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "equilibrium.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/bricks.hpp"
#include "solver/claim.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"
#include "wrapped.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Registry;
using biyos::Session;
using biyos::Timing;
using biyos::linalg::LinearSolver;
using biyos::linalg::Report;
using biyos::solver::Claimant;
using biyos::solver::Point;
using biyos::solver::Result;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::Harness;
using biyos::test::model_of;
using biyos::test::weighted;
using biyos::test::Wrapped;

using Reals = std::vector<Real>;

constexpr std::size_t kColumns = 40;
constexpr std::size_t kRows = 5;
constexpr Real kSkew = 1.0 + 1e-9;

class Watched final : public Wrapped
{
  public:
    Watched(std::unique_ptr<LinearSolver> inner, Index &largest)
        : Wrapped(std::move(inner)), largest_(largest)
    {
    }

  private:
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        Wrapped::do_factor(values, report, timing, deadline);
        largest_ = (std::max)(largest_, report.inertia.rank() + report.inertia.zero);
    }

    Index &largest_;
};

std::unique_ptr<LinearSolver> make_watched(const Registry &registry,
                                           Index &largest,
                                           const Lookup &lookup)
{
    return std::make_unique<Watched>(registry.make<LinearSolver>("lapack", lookup), largest);
}

void watch(Env &env, Index &largest)
{
    Registry &registry = env.registry();
    const auto factory = std::bind_front(make_watched, std::cref(registry), std::ref(largest));
    registry.add<LinearSolver>("watched", {}, factory);
    env.options().set_string(Option::LinalgFactor, "watched");
    env.options().set_string(Option::IpmKkt, "normal");
}

Equilibrium shared()
{
    Equilibrium problem{
        .variables = {kColumns, continuous(0.0, kInfinity)},
        .objective = weighted(Reals(kColumns, 1.0)),
        .rows = {},
    };
    for (std::size_t i = 0; i < kRows; ++i)
    {
        Reals weights(kColumns);
        for (std::size_t j = i; j < kColumns; j += kRows)
        {
            weights[j] = 1.0;
        }
        problem.rows.push_back({.function = weighted(weights), .lower = 1.0, .upper = 1.0});
    }
    return problem;
}

Equilibrium floored()
{
    Equilibrium problem = shared();
    for (std::size_t j = 0; j < kColumns; ++j)
    {
        Reals weights(kColumns);
        weights[j] = 1.0;
        problem.rows.push_back({.function = weighted(weights), .lower = 0.01});
    }
    return problem;
}

}

TEST(SparseTest, Certificate)
{
    const biyos::Variable half = continuous(0.0, kInfinity);
    Harness harness(model_of({
        .variables = {half, half},
        .rows = {{.function = weighted({1.0, 1.0}), .lower = -kInfinity, .upper = 1.0},
                 {.function = weighted({1.0, 1.0}), .lower = 3.0}},
    }));
    Index largest = 0;
    watch(harness.env, largest);
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    Point point{.x = Reals(2), .rows = {-1.0, kSkew}, .bounds = Reals(2)};
    Claimant claimant(harness.model,
                      harness.env.registry(),
                      harness.lookup,
                      deadline,
                      harness.timing);
    EXPECT_TRUE(claimant.refutes({.problem = harness.problem, .point = point, .objective = 0.0}));
    EXPECT_EQ(largest, 0);
}

TEST(SparseTest, Bound)
{
    for (const Equilibrium &problem : {shared(), floored()})
    {
        SCOPED_TRACE(problem.rows.size());
        Env env;
        biyos::solver::add_bricks(env.registry(), env.pool());
        Index largest = 0;
        watch(env, largest);
        Session session(env);
        session.change() = model_of(problem);
        const Result result = biyos::solver::solve(session);
        EXPECT_EQ(result.claim, Claim::Global);
        EXPECT_GT(largest, 0);
        EXPECT_LE(largest, biyos::to_index(kRows));
    }
}
