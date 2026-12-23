#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "mixed.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <span>
#include <string_view>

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

    biyos::tree::Evaluation evaluate(const biyos::tree::Node &node,
                                     const biyos::tree::Box &box,
                                     biyos::Real incumbent) override
    {
        rig_.env.interrupt().request();
        return explorer_.evaluate(node, box, incumbent);
    }

    void accept(const biyos::tree::Node &node) override { explorer_.accept(node); }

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
