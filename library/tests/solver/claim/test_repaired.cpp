#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "equilibrium.hpp"
#include "formula.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "pinned.hpp"
#include "solver/claim.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::TimingTree;
using biyos::to_index;
using biyos::solver::Claimant;
using biyos::solver::kNoBound;
using biyos::solver::Point;
using biyos::stopping::Check;
using biyos::stopping::Kind;
using biyos::stopping::Report;
using biyos::stopping::unchecked;
using biyos::stopping::Verdict;
using biyos::test::add_row;
using biyos::test::affine;
using biyos::test::chain;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::formula_model;
using biyos::test::Harness;
using biyos::test::kHuge;
using biyos::test::kLinks;
using biyos::test::model_of;
using biyos::test::Nodes;
using biyos::test::unary;
using biyos::test::variable;
using biyos::test::weighted;

using Reals = std::vector<Real>;

constexpr Real kDrift = 0x1p-30;
constexpr Real kFar = 0x1p16;
constexpr Real kTilt = 0x1p-14;

struct Vertex
{
    Reals x;
    Reals rows;
};

struct Ending
{
    Claim claim;
    Real bound;
    Reals rows;
    std::int64_t moves;
};

std::int64_t moves_of(const TimingTree &tree)
{
    std::int64_t moves = 0;
    for (const TimingTree::Node &node : tree.nodes())
    {
        moves += node.name == "correct" ? node.count : 0;
    }
    return moves;
}

Report converged()
{
    Check passed = unchecked(Kind::Convergence);
    passed.verdict = Verdict::Passed;
    return {.status = TerminationStatus::LocallySolved, .claim = Claim::Local, .checks = {passed}};
}

Ending claimed(const Model &model, const Vertex &vertex, bool interrupted = false)
{
    Harness harness(model);
    const Deadline deadline(harness.lookup, harness.env.clock(), harness.env.interrupt());
    Claimant claimant(harness.model,
                      harness.env.registry(),
                      harness.lookup,
                      deadline,
                      harness.timing);
    Report report = converged();
    Point point{.x = vertex.x, .rows = vertex.rows, .bounds = Reals(vertex.x.size())};
    const Real objective = harness.problem.sense() * harness.problem.objective(vertex.x);
    if (interrupted)
    {
        harness.env.interrupt().request();
    }
    const Real bound =
        claimant.claim(report,
                       {.problem = harness.problem, .point = point, .objective = objective});
    return {.claim = report.claim,
            .bound = bound,
            .rows = point.rows,
            .moves = moves_of(harness.tree)};
}

Real sign_of(ObjectiveSense sense)
{
    return sense == ObjectiveSense::Maximize ? -1.0 : 1.0;
}

Equilibrium stairs(std::size_t steps, ObjectiveSense sense = ObjectiveSense::Minimize)
{
    Equilibrium problem{
        .variables = {steps, continuous(0.0, kInfinity)},
        .objective = weighted(Reals(steps, sign_of(sense))),
        .sense = sense,
    };
    for (std::size_t j = 0; j < steps; ++j)
    {
        Reals weights(steps);
        weights[j] = 1.0;
        if (j + 1 < steps)
        {
            weights[j + 1] = -1.0;
        }
        problem.rows.push_back({.function = weighted(weights), .lower = 1.0});
    }
    return problem;
}

Vertex foot(std::size_t steps)
{
    Vertex vertex;
    Real drift = kDrift;
    for (std::size_t j = 0; j < steps; ++j)
    {
        vertex.x.push_back(static_cast<Real>(steps - j));
        vertex.rows.push_back(static_cast<Real>(j + 1) + drift);
        drift *= 0.5;
    }
    return vertex;
}

Offset exponential(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_EXP, x[0]);
}

Offset clouded(Model &model, Nodes x)
{
    const Offset sum =
        affine(model, 0.0, {x[0], x[0], x[0], x[0], x[0]}, {kHuge, 9.0, 9.0, -kHuge, -20.0});
    return unary(model, BIYOS_OP_LOG, sum);
}

Model climb()
{
    Model model = formula_model({continuous(0.0, kInfinity)}, {exponential});
    add_row(model, {.function = variable(0), .lower = 1.0});
    return model;
}

Equilibrium pressed(ObjectiveSense sense)
{
    return {.variables = {continuous(0.0, kInfinity)},
            .objective = weighted({sign_of(sense)}),
            .sense = sense,
            .rows = {{.function = variable(0), .lower = 1.0}}};
}

}

TEST(RepairTest, Once)
{
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        const Real sign = sign_of(sense);
        for (const Real drift : {0.0, kDrift})
        {
            SCOPED_TRACE(sign * (1.0 + drift));
            const Reals rows{1.0 + drift};
            const Ending ending = claimed(model_of(pressed(sense)), {.x = {1.0}, .rows = rows});
            EXPECT_EQ(ending.claim, Claim::Global);
            EXPECT_LE(sign * ending.bound, 1.0);
            EXPECT_EQ(ending.rows, rows);
            EXPECT_EQ(ending.moves, 1);
        }
    }
}

TEST(RepairTest, Repeated)
{
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        const Real sign = sign_of(sense);
        for (const std::size_t steps : {2U, 3U, 5U})
        {
            SCOPED_TRACE(sign * static_cast<Real>(steps));
            const Vertex vertex = foot(steps);
            const Ending ending = claimed(model_of(stairs(steps, sense)), vertex);
            EXPECT_EQ(ending.claim, Claim::Global);
            EXPECT_LE(sign * ending.bound, 0.5 * static_cast<Real>(steps * (steps + 1)));
            EXPECT_EQ(ending.rows, vertex.rows);
            EXPECT_EQ(ending.moves, to_index(steps));
        }
    }
}

TEST(RepairTest, Emptied)
{
    const Model model = model_of({
        .variables = {continuous(0.0, kInfinity), continuous(0.0, kInfinity)},
        .objective = weighted({0.23864, 1.0}),
        .rows = {{.function = weighted({1.0, 0.0})},
                 {.function = weighted({1.0, 0.0})},
                 {.function = weighted({0.0, 1.0}), .lower = 1.0}},
    });
    const Ending ending = claimed(model, {.x = {0.0, 1.0}, .rows = {1.0, 0.6, 1.0 - kDrift}});
    EXPECT_EQ(ending.claim, Claim::Global);
    EXPECT_LE(ending.bound, 1.0);
    EXPECT_EQ(ending.moves, 2);
}

TEST(RepairTest, Closer)
{
    const Model model = model_of({
        .variables = {3, continuous(0.0, kInfinity)},
        .objective = weighted({1.0, kTilt - 1.0, 0.9375}),
        .rows = {{.function = weighted({1.0, -1.0, 0.0})},
                 {.function = weighted({0.0, kTilt, 1.0})}},
    });
    const Ending ending = claimed(model, {.x = Reals(3), .rows = {1.0, 1.0}});
    EXPECT_EQ(ending.claim, Claim::Global);
    EXPECT_LE(ending.bound, 0.0);
    EXPECT_EQ(ending.moves, 2);
}

TEST(RepairTest, Limit)
{
    EXPECT_EQ(claimed(model_of(stairs(8)), foot(8)).claim, Claim::Global);
    const Ending ending = claimed(model_of(stairs(9)), foot(9));
    EXPECT_EQ(ending.claim, Claim::Local);
    EXPECT_EQ(ending.moves, 8);
}

TEST(RepairTest, Endless)
{
    const Reals links(kLinks.begin(), kLinks.end());
    const Ending ending =
        claimed(chain(1.0, continuous(0.0, kInfinity)), {.x = Reals(3), .rows = links});
    EXPECT_EQ(ending.claim, Claim::Local);
    EXPECT_EQ(ending.bound, kNoBound);
    EXPECT_EQ(ending.rows, links);
    EXPECT_EQ(ending.moves, 1);
}

TEST(RepairTest, Distant)
{
    const Model model = model_of({
        .variables = {continuous(0.0, kInfinity), continuous(0.0, kFar)},
        .objective = weighted({1.0, -1.0}),
        .rows = {{.function = weighted({1.0, -1.0}), .lower = 0.0}},
    });
    const Ending ending = claimed(model, {.x = {kFar, kFar}, .rows = {1.0 + kDrift}});
    EXPECT_EQ(ending.claim, Claim::Global);
    EXPECT_LE(ending.bound, 0.0);
    EXPECT_EQ(ending.moves, 1);
}

TEST(RepairTest, Hopeless)
{
    Vertex above = foot(2);
    above.x = {3.0, 2.0};
    const Ending ending = claimed(model_of(stairs(2)), above);
    EXPECT_EQ(ending.claim, Claim::Local);
    EXPECT_EQ(ending.moves, 1);
}

TEST(RepairTest, Spared)
{
    Equilibrium loose = pressed(ObjectiveSense::Minimize);
    loose.variables.front().lower = -kInfinity;
    for (const Ending &ending : {claimed(model_of(loose), {.x = {1.0}, .rows = {1.0}}),
                                 claimed(model_of(stairs(2)), foot(2), true)})
    {
        EXPECT_EQ(ending.claim, Claim::Local);
        EXPECT_EQ(ending.moves, 0);
    }
}

TEST(RepairTest, Expression)
{
    const Ending ending = claimed(climb(), {.x = {1.0}, .rows = {std::numbers::e}});
    EXPECT_EQ(ending.claim, Claim::Global);
    EXPECT_LE(ending.bound, std::numbers::e);
    EXPECT_EQ(ending.moves, 1);
}

TEST(RepairTest, Undefined)
{
    const Model model = formula_model({continuous(1.0, 1.0)}, {clouded});
    const Ending ending = claimed(model, {.x = {1.0}, .rows = {}});
    EXPECT_EQ(ending.claim, Claim::Local);
    EXPECT_EQ(ending.bound, kNoBound);
}
