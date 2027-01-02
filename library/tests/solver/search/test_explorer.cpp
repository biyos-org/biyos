#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "mixed.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "rig.hpp"
#include "solver/result.hpp"
#include "solver/search/explorer.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::TerminationStatus;
using biyos::branch::BranchingRule;
using biyos::solver::search::Explorer;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::failure;
using biyos::test::Mixed;
using biyos::test::Rig;
using biyos::tree::Node;

constexpr Node kNode{.id = 0,
                     .bound = 0.5,
                     .proven = 0.25,
                     .estimate = 0.5,
                     .parent = 0,
                     .depth = 0,
                     .start = 0,
                     .count = 0,
                     .live = 0,
                     .state = biyos::tree::State::Open};
constexpr biyos::tree::Bounds kBounds{.pruning = 2.5, .proven = 1.5};
constexpr biyos::Real kWide = 1e12;
constexpr biyos::Real kNear = 1e-5;
constexpr biyos::Real kSlope = -0.8;
constexpr biyos::Real kReach = 2.995;
constexpr std::string_view kStale =
    "internal error: solver: tree node other than the one last evaluated";

struct Seen
{
    std::optional<Node> node;
};

class Watcher final : public BranchingRule
{
  public:
    explicit Watcher(Seen &seen) : seen_(seen) {}

  private:
    biyos::branch::Split do_split(const biyos::branch::Subject &subject) override
    {
        seen_.node = subject.node;
        return {};
    }

    Seen &seen_;
};

struct Watching
{
    Seen *seen;

    std::unique_ptr<BranchingRule> operator()(const biyos::Lookup &) const
    {
        return std::make_unique<Watcher>(*seen);
    }
};

class Interrupting final : public biyos::tree::Explorer
{
  public:
    Interrupting(Rig &rig, Explorer &explorer) : rig_(rig), explorer_(explorer) {}

    biyos::tree::Depths depths(const biyos::tree::Box &box) const override
    {
        return explorer_.depths(box);
    }

    biyos::tree::Evaluation evaluate(const biyos::tree::Node &node,
                                     const biyos::tree::Box &box,
                                     biyos::Real incumbent) override
    {
        rig_.env.interrupt().request();
        return explorer_.evaluate(node, box, incumbent);
    }

    void accept(const biyos::tree::Node &node) override { explorer_.accept(node); }

    void hold(const biyos::tree::Node &node) override { explorer_.hold(node); }

    std::span<const biyos::tree::Branch> split(const biyos::tree::Node &node,
                                               const biyos::tree::Box &box,
                                               const biyos::tree::Bounds &bounds) override
    {
        return explorer_.split(node, box, bounds);
    }

  private:
    Rig &rig_;
    Explorer &explorer_;
};

biyos::tree::Result searched(Rig &rig, biyos::tree::Explorer &explorer)
{
    biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
    return search.run(explorer, rig.deadline, rig.timing);
}

Mixed uneven()
{
    return {
        .columns = {biyos::test::integer(0.0, 10.0), biyos::test::integer(0.0, 1.0)},
        .linear = {-6.0, -1.0},
        .squares = {1.0, 1.0},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = 20.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed shallow()
{
    return {
        .columns = {biyos::test::integer(0.0, 4.0), biyos::test::continuous(0.0, 3.0)},
        .linear = {-3e-5, 1.0},
        .squares = {1e-5, 0.0},
        .rows = {{.linear = {}, .squares = {0.0, 1.0}, .lower = 1.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed sloped()
{
    return {.columns = {biyos::test::integer(0.0, 10.0), biyos::test::continuous(0.0, 10.0)},
            .linear = {-1.0, 1000.0},
            .squares = {},
            .rows = {{.linear = {1e-4, 1e-4},
                      .squares = {},
                      .lower = -biyos::kInfinity,
                      .upper = 1e-4 * kReach}},
            .sense = biyos::ObjectiveSense::Minimize};
}

bool judging(const biyos::TimingTree::Node &timed)
{
    return timed.name == "exact";
}

Mixed bent(Mixed mixed)
{
    Mixed::Row row{.linear = {},
                   .squares = std::vector<biyos::Real>(mixed.columns.size(), 0.0),
                   .lower = -biyos::kInfinity,
                   .upper = 0.0};
    row.squares.back() = -1.0;
    mixed.rows.push_back(row);
    return mixed;
}

Mixed cancelled(Mixed mixed)
{
    const std::size_t columns = mixed.columns.size();
    Mixed::Row equal{.linear = std::vector<biyos::Real>(columns, 0.0),
                     .squares = {},
                     .lower = 0.0,
                     .upper = 0.0};
    equal.linear.insert(equal.linear.end(), {1.0, -1.0});
    mixed.columns.insert(mixed.columns.end(),
                         {biyos::test::continuous(0.0, 1.0), biyos::test::continuous(0.0, 1.0)});
    mixed.linear.resize(columns, 0.0);
    mixed.linear.insert(mixed.linear.end(), {kWide, -kWide});
    mixed.rows.push_back(equal);
    return mixed;
}

Explorer explorer_of(Rig &rig)
{
    return {rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing};
}

}

TEST(ExplorerTest, Incumbent)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    ASSERT_TRUE(result.tree.incumbent);
    ASSERT_EQ(explorer.incumbent().size(), 2U);
    const biyos::Real whole = explorer.incumbent()[0];
    EXPECT_TRUE(biyos::holds(biyos::VariableKind::Integer, whole, rig.tolerances));
    const biyos::Real objective = rig.problem.objective(explorer.incumbent());
    EXPECT_TRUE(biyos::identical(objective, result.tree.incumbent->objective));
}

TEST(ExplorerTest, Depths)
{
    const Mixed mixed{.columns = {biyos::test::binary(),
                                  biyos::test::integer(0.0, 9.0),
                                  biyos::test::continuous(0.0, 9.0)},
                      .linear = {1.0, 1.0, 1.0},
                      .squares = {},
                      .rows = {},
                      .sense = biyos::ObjectiveSense::Minimize};
    Rig rig(built(mixed), {.presolve = false});
    const Explorer explorer = explorer_of(rig);
    const biyos::tree::Depths depths = explorer.depths(rig.node.box().value());
    EXPECT_EQ(depths.choices, 2);
    EXPECT_EQ(depths.reach, 5);
}

TEST(ExplorerTest, Best)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    ASSERT_TRUE(searched(rig, explorer).tree.incumbent);
    const biyos::solver::Point &best = explorer.best();
    EXPECT_TRUE(std::ranges::equal(best.x, explorer.incumbent(), biyos::identical));
    ASSERT_EQ(best.bounds.size(), 2U);
    EXPECT_NEAR(best.bounds[0], kSlope, kNear);
    EXPECT_NEAR(best.bounds[1], 0.0, kNear);
    ASSERT_EQ(best.rows.size(), 1U);
    EXPECT_NEAR(best.rows[0], 0.0, kNear);
}

TEST(ExplorerTest, Settled)
{
    Rig rig(biyos::test::joined(kWide));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    ASSERT_TRUE(result.tree.incumbent);
    const std::span<const biyos::Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), 2U);
    EXPECT_TRUE(rig.tolerances.satisfies_lower(x[0] + x[1], 1.0));
}

TEST(ExplorerTest, Interrupted)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    Interrupting interrupting(rig, explorer);
    const biyos::tree::Result result = searched(rig, interrupting);
    EXPECT_EQ(result.report.status, TerminationStatus::UserStop);
    EXPECT_EQ(result.tree.nodes, 1);
}

TEST(ExplorerTest, Late)
{
    Rig rig(built(bowl()), {.time = 0.0});
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    EXPECT_EQ(result.report.status, TerminationStatus::TimeLimit);
    EXPECT_EQ(result.tree.nodes, 0);
}

TEST(ExplorerTest, Empty)
{
    const Mixed empty{.columns = {biyos::test::integer(2.3, 2.7)},
                      .linear = {1.0},
                      .squares = {1.0},
                      .rows = {},
                      .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(empty), {.presolve = presolve});
        EXPECT_FALSE(rig.node.box());
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.report.status, TerminationStatus::Infeasible);
        EXPECT_EQ(result.report.claim, biyos::Claim::Global);
        EXPECT_EQ(result.tree.nodes, 0);
    }
}

TEST(ExplorerTest, Near)
{
    const Mixed near{.columns = {biyos::test::integer(2.0000005, 5.0)},
                     .linear = {-4.8},
                     .squares = {1.0},
                     .rows = {},
                     .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(near), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.report.status, TerminationStatus::Optimal);
        ASSERT_EQ(explorer.incumbent().size(), 1U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 2.0));
    }
}

TEST(ExplorerTest, Derived)
{
    const Mixed derived{
        .columns = {biyos::test::integer(0.0, 10.0)},
        .linear = {1.0},
        .squares = {},
        .rows = {{.linear = {10.0}, .squares = {}, .lower = 23.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(derived), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        ASSERT_TRUE(result.tree.incumbent);
        ASSERT_EQ(explorer.incumbent().size(), 1U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 3.0));
    }
}

TEST(ExplorerTest, BigM)
{
    const Mixed big{
        .columns = {biyos::test::binary(), biyos::test::continuous(0.0, 5.0)},
        .linear = {2.0, -1.0},
        .squares = {},
        .rows = {{.linear = {-1e6, 1.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = 0.0}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const Mixed &model : {big, bent(big), cancelled(big)})
    {
        for (const bool presolve : {true, false})
        {
            Rig rig(built(model), {.presolve = presolve});
            Explorer explorer = explorer_of(rig);
            const biyos::tree::Result result = searched(rig, explorer);
            ASSERT_TRUE(result.tree.incumbent);
            ASSERT_EQ(explorer.incumbent().size(), model.columns.size());
            EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 1.0));
        }
    }
}

TEST(ExplorerTest, Steep)
{
    const Mixed steep{
        .columns = {biyos::test::integer(0.0, 5.0)},
        .linear = {1.0},
        .squares = {},
        .rows = {{.linear = {1e6}, .squares = {}, .lower = 1e6 + 5.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(steep), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        ASSERT_TRUE(result.tree.incumbent);
        ASSERT_EQ(explorer.incumbent().size(), 1U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 2.0));
    }
}

TEST(ExplorerTest, Exact)
{
    Rig rig(built(sloped()));
    const biyos::tree::Box box = rig.node.box().value();
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Evaluation evaluation = explorer.evaluate(kNode, box, biyos::kInfinity);
    ASSERT_TRUE(evaluation.proved);
    EXPECT_GT(evaluation.exact, evaluation.bound);
    EXPECT_NEAR(evaluation.exact, -kReach, kNear);
}

TEST(ExplorerTest, ExactSpared)
{
    Rig rig(built(sloped()));
    const biyos::tree::Box box = rig.node.box().value();
    Explorer explorer = explorer_of(rig);
    EXPECT_EQ(explorer.evaluate(kNode, box, -kReach - 1.0).exact, -biyos::kInfinity);
    Node refuted = kNode;
    refuted.proven = biyos::kInfinity;
    EXPECT_EQ(explorer.evaluate(refuted, box, biyos::kInfinity).exact, -biyos::kInfinity);
    EXPECT_TRUE(std::ranges::none_of(rig.tree.nodes(), judging));
}

TEST(ExplorerTest, Nonconvex)
{
    const Mixed nonconvex{
        .columns = {biyos::test::integer(0.0, 4.0), biyos::test::continuous(0.0, 3.0)},
        .linear = {-4.0, 1.0},
        .squares = {1.0, 0.0},
        .rows = {{.linear = {}, .squares = {0.0, 1.0}, .lower = 1.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(nonconvex), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.tree.nodes, 1);
        EXPECT_EQ(result.report.claim, biyos::Claim::Local);
        ASSERT_EQ(explorer.incumbent().size(), 2U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 2.0));
    }
}

TEST(ExplorerTest, Fractional)
{
    for (const bool presolve : {true, false})
    {
        Rig rig(built(shallow()), {.presolve = presolve});
        const biyos::tree::Box box = rig.node.box().value();
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Evaluation evaluation = explorer.evaluate(kNode, box, biyos::kInfinity);
        ASSERT_TRUE(evaluation.candidate);
        EXPECT_FALSE(evaluation.proved);
        EXPECT_NEAR(evaluation.bound, 1.0, 1e-3);
        EXPECT_LT(evaluation.exact, 0.5);
        const std::span<const biyos::tree::Branch> branches = explorer.split(kNode, box, kBounds);
        ASSERT_EQ(branches.size(), 2U);
        EXPECT_NEAR(branches[0].estimate, 1.0, 1e-3);
        EXPECT_NEAR(branches[1].estimate, 1.0, 1e-3);
    }
}

TEST(ExplorerTest, Received)
{
    Rig rig(built(shallow()), {.limit = 1});
    const biyos::tree::Box box = rig.node.box().value();
    ASSERT_FALSE(rig.node.solve(box, rig.deadline, rig.timing).converged);
    Explorer explorer = explorer_of(rig);
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    const std::span<const biyos::tree::Branch> branches = explorer.split(kNode, box, kBounds);
    ASSERT_EQ(branches.size(), 2U);
    EXPECT_TRUE(biyos::identical(branches[0].estimate, kNode.estimate));
    EXPECT_TRUE(biyos::identical(branches[1].estimate, kNode.estimate));
}

TEST(ExplorerTest, Still)
{
    Rig rig(built(shallow()));
    const biyos::tree::Box box = rig.node.box().value();
    Explorer explorer = explorer_of(rig);
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    const biyos::Real value = explorer.split(kNode, box, kBounds)[0].estimate;
    const auto forks = [&](biyos::Real estimate)
    {
        Node node = kNode;
        node.estimate = estimate;
        static_cast<void>(explorer.evaluate(node, box, biyos::kInfinity));
        return explorer.split(node, box, kBounds).size();
    };
    EXPECT_EQ(forks(value), 0U);
    EXPECT_EQ(forks(value - 0.5), 2U);
    EXPECT_EQ(forks(value + 0.5), 2U);
}

TEST(ExplorerTest, Flat)
{
    const Mixed flat{
        .columns = {biyos::test::integer(0.0, 1e6), biyos::test::continuous(0.0, 3.0)},
        .linear = {0.0, 1.0},
        .squares = {},
        .rows = {{.linear = {}, .squares = {0.0, 1.0}, .lower = 1.0, .upper = biyos::kInfinity}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(flat), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.tree.nodes, 1);
        EXPECT_EQ(result.report.claim, biyos::Claim::Local);
        EXPECT_TRUE(result.tree.incumbent);
    }
}

TEST(ExplorerTest, OpenGap)
{
    const Mixed sparse{
        .columns = {biyos::test::integer(0.0, 6.0), biyos::test::integer(0.0, 3.0)},
        .linear = {1.0, 0.0},
        .squares = {},
        .rows = {{.linear = {3.0, 5.0}, .squares = {}, .lower = 19.0, .upper = 19.0}},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(sparse), {.presolve = presolve});
        rig.env.options().set_double(biyos::Option::TreeGapAbs, biyos::kInfinity);
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        ASSERT_TRUE(result.tree.incumbent);
        ASSERT_EQ(explorer.incumbent().size(), 2U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[0], 3.0));
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[1], 2.0));
    }
}

TEST(ExplorerTest, Convex)
{
    const Mixed pinned{
        .columns = {biyos::test::integer(-2.0, 2.0), biyos::test::integer(-1.0, 2.0)},
        .linear = {1.7056174563212125, 1.3022005678276634},
        .squares = {-0.40876295536112595, -0.57480955649840659},
        .rows = {{.linear = {-0.74131988285167516, 0.42607642376677024},
                  .squares = {},
                  .lower = 0.85215284753354048,
                  .upper = 0.85215284753354048}},
        .sense = biyos::ObjectiveSense::Maximize};
    for (const bool presolve : {true, false})
    {
        Rig rig(built(pinned), {.presolve = presolve});
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Result result = searched(rig, explorer);
        EXPECT_EQ(result.report.claim, biyos::Claim::Global) << "presolve " << presolve;
        ASSERT_EQ(explorer.incumbent().size(), 2U);
        EXPECT_TRUE(biyos::identical(explorer.incumbent()[1], 2.0));
    }
}

TEST(ExplorerTest, Stopped)
{
    const Mixed centred{
        .columns = {biyos::test::integer(-2.0, 2.0), biyos::test::continuous(0.0, 3.0)},
        .linear = {0.0, -0.6},
        .squares = {1.0, 1.0},
        .rows = {},
        .sense = biyos::ObjectiveSense::Minimize};
    for (const Mixed &model : {centred, bent(centred)})
    {
        Rig rig(built(model), {.presolve = false, .limit = 1});
        const biyos::tree::Box box = rig.node.box().value();
        const biyos::solver::search::NodeResult solved =
            rig.node.solve(box, rig.deadline, rig.timing);
        ASSERT_TRUE(solved.point);
        ASSERT_FALSE(solved.converged);
        ASSERT_TRUE(biyos::holds(biyos::VariableKind::Integer, (*solved.point)[0], rig.tolerances));
        Explorer explorer = explorer_of(rig);
        const biyos::tree::Evaluation evaluation = explorer.evaluate(kNode, box, biyos::kInfinity);
        ASSERT_TRUE(evaluation.candidate);
        const std::span<const biyos::tree::Branch> branches = explorer.split(kNode, box, kBounds);
        ASSERT_EQ(branches.size(), 2U);
        EXPECT_EQ(branches[0].changes[0].column, 0);
    }
}

TEST(ExplorerTest, Point)
{
    Rig rig(built(uneven()));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Box box = rig.node.box().value();
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    const std::span<const biyos::tree::Branch> branches = explorer.split(kNode, box, kBounds);
    ASSERT_EQ(branches.size(), 2U);
    EXPECT_EQ(branches[0].changes[0].column, 1);
}

TEST(ExplorerTest, Floor)
{
    const Mixed off{.columns = {biyos::test::integer(0.0, 4.0)},
                    .linear = {-4.8},
                    .squares = {1.0},
                    .rows = {},
                    .sense = biyos::ObjectiveSense::Minimize};
    Rig rig(built(off));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Box box = rig.node.box().value();
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    const std::span<const biyos::tree::Branch> branches = explorer.split(kNode, box, kBounds);
    ASSERT_EQ(branches.size(), 2U);
    for (const biyos::tree::Branch &branch : branches)
    {
        ASSERT_EQ(branch.changes.size(), 1U);
    }
    const biyos::tree::Change below = branches[0].changes[0];
    const biyos::tree::Change above = branches[1].changes[0];
    EXPECT_EQ(below.side, biyos::tree::Side::Upper);
    EXPECT_TRUE(biyos::identical(below.value, 2.0));
    EXPECT_EQ(above.side, biyos::tree::Side::Lower);
    EXPECT_TRUE(biyos::identical(above.value, 3.0));
}

TEST(ExplorerTest, Merged)
{
    Rig rig(built(bowl()));
    Seen seen;
    rig.env.registry().add_user<BranchingRule>("watch", Watching{.seen = &seen});
    rig.env.options().set_string(biyos::Option::BranchRule, "watch");
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Box box = rig.node.box().value();
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    static_cast<void>(explorer.split(kNode, box, kBounds));
    ASSERT_TRUE(seen.node);
    EXPECT_TRUE(biyos::identical(seen.node->bound, kBounds.pruning));
    EXPECT_TRUE(biyos::identical(seen.node->proven, kBounds.proven));
}

TEST(ExplorerTest, Stale)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Box box = rig.node.box().value();
    Node other = kNode;
    other.id = kNode.id + 1;
    static_cast<void>(explorer.evaluate(kNode, box, biyos::kInfinity));
    const auto accepted = [&] { explorer.accept(other); };
    const auto split = [&] { static_cast<void>(explorer.split(other, box, kBounds)); };
    EXPECT_EQ(failure(accepted, ErrorKind::Internal), kStale);
    EXPECT_EQ(failure(split, ErrorKind::Internal), kStale);
}
