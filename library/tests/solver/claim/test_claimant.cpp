#include "bound.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "model/model.hpp"
#include "pinned.hpp"
#include "solver/claim.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::identical;
using biyos::ObjectiveSense;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::solver::Claimant;
using biyos::solver::Point;
using biyos::stopping::Check;
using biyos::stopping::Kind;
using biyos::stopping::Report;
using biyos::stopping::unchecked;
using biyos::stopping::Verdict;
using biyos::test::Harness;
using biyos::test::kOptimum;
using biyos::test::kPrices;
using biyos::test::kVertex;
using biyos::test::lp;

Real claimed(Claimant &claimant, Harness &harness, const std::array<Real, 2> &prices)
{
    Check passed = unchecked(Kind::Convergence);
    passed.verdict = Verdict::Passed;
    Report report{.status = TerminationStatus::LocallySolved,
                  .claim = Claim::Local,
                  .checks = {passed}};
    Point point{.x = {kVertex.begin(), kVertex.end()},
                .rows = {prices.begin(), prices.end()},
                .bounds = {0.0, 0.0}};
    const Real objective = harness.problem.sense() * kOptimum;
    return claimant.claim(report,
                          {.problem = harness.problem, .point = point, .objective = objective});
}

std::vector<Real> bounds_of(ObjectiveSense sense, const std::vector<std::array<Real, 2>> &prices)
{
    Harness harness(lp(sense));
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    Claimant claimant(harness.model,
                      harness.env.registry(),
                      harness.lookup,
                      deadline,
                      harness.timing);
    std::vector<Real> bounds;
    for (const std::array<Real, 2> &pair : prices)
    {
        bounds.push_back(harness.problem.sense() * claimed(claimant, harness, pair));
    }
    return bounds;
}

}

TEST(ClaimantTest, Best)
{
    constexpr std::array kIdle{0.0, 0.0};
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        const Real weak = bounds_of(sense, {kIdle}).front();
        const std::vector<Real> bounds = bounds_of(sense, {kIdle, kPrices, kIdle});
        EXPECT_TRUE(identical(bounds[0], weak));
        EXPECT_GT(bounds[1], weak);
        EXPECT_TRUE(identical(bounds[2], bounds[1]));
    }
}
