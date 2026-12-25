#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "explorers.hpp"
#include "fixture.hpp"
#include "knapsack.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using biyos::Claim;
using biyos::Index;
using biyos::kInfinity;
using biyos::Option;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::test::bounded;
using biyos::test::enumerated;
using biyos::test::estimated;
using biyos::test::exact;
using biyos::test::expect;
using biyos::test::Greedy;
using biyos::test::infeasible;
using biyos::test::kColumns;
using biyos::test::kFound;
using biyos::test::kItems;
using biyos::test::Knapsack;
using biyos::test::knapsack_of;
using biyos::test::Scripted;
using biyos::test::Step;
using biyos::test::unresolved;
using biyos::tree::Bounds;
using biyos::tree::Box;
using biyos::tree::Branch;
using biyos::tree::Candidate;
using biyos::tree::Evaluation;
using biyos::tree::Explorer;
using biyos::tree::Node;
using biyos::tree::Result;

std::vector<Step> refuted()
{
    return {{bounded(0.0), 2}, {infeasible(true), 0}, {infeasible(true), 0}};
}

std::vector<Step> closed()
{
    return {{exact(bounded(0.0), 9.5), 2}, {bounded(10.0, kFound), 0}};
}

constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();

class Stopped final : public Explorer
{
  public:
    Stopped(std::vector<Step> steps, std::function<void()> stop)
        : last_(steps.size() - 1), script_(std::move(steps)), stop_(std::move(stop))
    {
    }

    Evaluation evaluate(const Node &node, const Box &box, Real incumbent) override
    {
        if (node.id == last_)
        {
            stop_();
        }
        return script_.evaluate(node, box, incumbent);
    }

    void accept(const Node &node) override { script_.accept(node); }

    std::span<const Branch> split(const Node &node, const Box &box, const Bounds &bounds) override
    {
        return script_.split(node, box, bounds);
    }

  private:
    std::uint64_t last_;
    Scripted script_;
    std::function<void()> stop_;
};

class VerdictTest : public biyos::test::SearchFixture
{
  protected:
    Result limited(std::vector<Step> steps, Index nodes)
    {
        options_.set_int(Option::NodeLimit, nodes);
        return scripted(std::move(steps));
    }

    Result late(std::vector<Step> steps)
    {
        options_.set_double(Option::TimeLimit, 1.0);
        Stopped explorer(std::move(steps), [this] { clock_.advance_wall(1s); });
        return searched(explorer, kColumns);
    }

    Result interrupted(std::vector<Step> steps)
    {
        Stopped explorer(std::move(steps), [this] { interrupt_.request(); });
        return searched(explorer, kColumns);
    }
};

}

TEST_F(VerdictTest, Infeasible)
{
    const Result result = scripted(refuted());
    expect(result, TerminationStatus::Infeasible, Claim::Global);
    EXPECT_EQ(result.tree.proven, kInfinity);
    EXPECT_FALSE(result.tree.incumbent);
}

TEST_F(VerdictTest, EstimatedRoot)
{
    const Result result =
        scripted({{estimated(5.0), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    expect(result, TerminationStatus::Infeasible, Claim::Global);
    EXPECT_EQ(result.tree.proven, kInfinity);
}

TEST_F(VerdictTest, InfiniteBound)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(kInfinity), 2}, {infeasible(true), 0}});
    expect(result, TerminationStatus::Infeasible, Claim::Global);
    EXPECT_EQ(result.tree.nodes, 3);
}

TEST_F(VerdictTest, LocallyInfeasible)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {infeasible(true), 0}, {infeasible(false), 0}});
    expect(result, TerminationStatus::LocallyInfeasible, Claim::Local);
    EXPECT_EQ(result.tree.proven, 0.0);
}

TEST_F(VerdictTest, NotNumber)
{
    const Result result = scripted({{bounded(0.0), 2}, {bounded(kNaN), 0}, {infeasible(true), 0}});
    expect(result, TerminationStatus::NotSolved, Claim::None);
}

TEST_F(VerdictTest, NoExactPoint)
{
    const Result missed = scripted({{exact(infeasible(false), kInfinity), 0}});
    expect(missed, TerminationStatus::LocallyInfeasible, Claim::Local);
    EXPECT_EQ(missed.tree.proven, kInfinity);
    const Result stuck = scripted({{exact(unresolved(), kInfinity), 0}});
    expect(stuck, TerminationStatus::NotSolved, Claim::None);
    EXPECT_EQ(stuck.tree.proven, kInfinity);
}

TEST_F(VerdictTest, NoExactPointAbove)
{
    const Result missed = scripted(
        {{exact(bounded(3.0), kInfinity), 2}, {infeasible(false), 0}, {infeasible(true), 0}});
    expect(missed, TerminationStatus::LocallyInfeasible, Claim::Local);
    EXPECT_EQ(missed.tree.nodes, 3);
    const Result empty = scripted(
        {{exact(bounded(3.0), kInfinity), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    expect(empty, TerminationStatus::Infeasible, Claim::Global);
}

TEST_F(VerdictTest, Undecided)
{
    for (const Evaluation &evaluation :
         {unresolved(), bounded(3.0), estimated(3.0), estimated(kInfinity)})
    {
        expect(scripted({{evaluation, 0}}), TerminationStatus::NotSolved, Claim::None);
        expect(scripted({{bounded(0.0), 2}, {infeasible(false), 0}, {evaluation, 0}}),
               TerminationStatus::NotSolved,
               Claim::None);
    }
}

TEST_F(VerdictTest, Unresolved)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(10.0, kFound), 0}, {unresolved(), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.proven, 0.0);
}

TEST_F(VerdictTest, Unconverged)
{
    const Candidate found{.objective = 10.0, .converged = false};
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(10.0, found), 0}, {unresolved(), 0}});
    expect(result, TerminationStatus::NotSolved, Claim::None);
}

TEST_F(VerdictTest, NoObjective)
{
    const Candidate refused{.objective = kInfinity, .converged = true};
    const Result result =
        scripted({{bounded(0.0, refused), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    expect(result, TerminationStatus::Infeasible, Claim::Global);
    EXPECT_FALSE(result.tree.incumbent);
}

TEST_F(VerdictTest, NoBound)
{
    allow({.absolute = kInfinity, .relative = 0.0});
    expect(scripted({{unresolved(kFound), 0}}), TerminationStatus::LocallySolved, Claim::Local);
    allow({.absolute = 0.0, .relative = kInfinity});
    expect(scripted({{unresolved(kFound), 0}}), TerminationStatus::LocallySolved, Claim::Local);
    expect(scripted({{bounded(0.0, kFound), 2}}), TerminationStatus::Optimal, Claim::Global);
}

TEST_F(VerdictTest, NodeLimit)
{
    options_.set_int(Option::NodeLimit, 3);
    const Knapsack knapsack = knapsack_of(1);
    Greedy greedy(knapsack, true);
    const Result result = searched(greedy, kItems);
    EXPECT_EQ(result.report.status, TerminationStatus::NodeLimit);
    EXPECT_EQ(result.tree.nodes, 3);
    EXPECT_GT(result.tree.open, 0);
    EXPECT_LE(result.tree.proven, enumerated(knapsack));
    EXPECT_GT(result.tree.proven, -kInfinity);
}

TEST_F(VerdictTest, LastNode)
{
    expect(limited(refuted(), 2), TerminationStatus::NodeLimit, Claim::None);
    expect(limited(refuted(), 3), TerminationStatus::Infeasible, Claim::Global);
    expect(limited({{infeasible(true), 0}}, 1), TerminationStatus::Infeasible, Claim::Global);
}

TEST_F(VerdictTest, LastMoment)
{
    expect(late(refuted()), TerminationStatus::Infeasible, Claim::Global);
}

TEST_F(VerdictTest, LastInterrupt)
{
    expect(interrupted(refuted()), TerminationStatus::Infeasible, Claim::Global);
}

TEST_F(VerdictTest, ExactBeforeLimit)
{
    expect(limited(closed(), 2), TerminationStatus::Optimal, Claim::Global);
    options_.set_int(Option::NodeLimit, 100);
    expect(interrupted(closed()), TerminationStatus::Optimal, Claim::Global);
}

TEST_F(VerdictTest, ExactBeforeDeadline)
{
    expect(late(closed()), TerminationStatus::Optimal, Claim::Global);
}

TEST_F(VerdictTest, CutShort)
{
    const std::vector<Step> steps{{bounded(0.0), 2}, {infeasible(true), 0}, {unresolved(), 0}};
    expect(late(steps), TerminationStatus::TimeLimit, Claim::None);
}

TEST_F(VerdictTest, Interrupted)
{
    const std::vector<Step> steps{{bounded(0.0), 2}, {infeasible(true), 0}, {unresolved(), 0}};
    expect(interrupted(steps), TerminationStatus::UserStop, Claim::None);
}

TEST_F(VerdictTest, Unproved)
{
    for (unsigned seed = 1; seed <= 20; ++seed)
    {
        const Knapsack knapsack = knapsack_of(seed);
        Greedy greedy(knapsack, false);
        const Result result = searched(greedy, kItems);
        EXPECT_NE(result.report.claim, Claim::Global);
        EXPECT_EQ(result.tree.proven, -kInfinity);
    }
}
