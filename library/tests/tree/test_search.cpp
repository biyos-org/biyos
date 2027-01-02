#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "explorers.hpp"
#include "fixture.hpp"
#include "knapsack.hpp"
#include "nan.hpp"
#include "tree/search.hpp"
#include "tree/select/best.hpp"
#include "tree/select/select.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::TimingTree;
using biyos::to_size;
using biyos::test::bounded;
using biyos::test::claimed;
using biyos::test::enumerated;
using biyos::test::estimated;
using biyos::test::expect;
using biyos::test::Greedy;
using biyos::test::Halving;
using biyos::test::infeasible;
using biyos::test::kColumns;
using biyos::test::kFar;
using biyos::test::kFound;
using biyos::test::kHalfGap;
using biyos::test::kItems;
using biyos::test::kNaN;
using biyos::test::Knapsack;
using biyos::test::knapsack_of;
using biyos::test::Scripted;
using biyos::test::Seen;
using biyos::test::Step;
using biyos::test::unresolved;
using biyos::tree::Best;
using biyos::tree::better;
using biyos::tree::Candidate;
using biyos::tree::Depths;
using biyos::tree::Entry;
using biyos::tree::NodeSelector;
using biyos::tree::Result;

constexpr unsigned kInstances = 20;
constexpr Index kDepth = 6;
constexpr Candidate kLoose{.objective = kFound.objective, .converged = false};
constexpr Candidate kClose{.objective = kFound.objective + 0.5, .converged = true};
constexpr Candidate kBeyond{.objective = kFound.objective + 1.5, .converged = true};

struct Told
{
    std::optional<Depths> depths;
    std::vector<Entry> entries;
    std::vector<Real> incumbents;
};

class Recorded final : public NodeSelector
{
  public:
    explicit Recorded(Told &told) : told_(told) {}

    void start(Depths depths) override
    {
        EXPECT_TRUE(told_.entries.empty());
        told_.depths = depths;
        best_.start(depths);
    }

    void open(const Entry &entry) override
    {
        told_.entries.push_back(entry);
        best_.open(entry);
    }

    void close(const Entry &entry) override { best_.close(entry); }

    std::optional<Index> next(Real incumbent) const override
    {
        told_.incumbents.push_back(incumbent);
        return best_.next(incumbent);
    }

  private:
    Told &told_;
    Best best_;
};

class Stack final : public NodeSelector
{
  public:
    void start(Depths) override {}

    void open(const Entry &entry) override { entries_.push_back(entry); }

    void close(const Entry &entry) override
    {
        std::erase_if(entries_, [&entry](const Entry &open) { return open.slot == entry.slot; });
    }

    std::optional<Index> next(Real) const override
    {
        if (entries_.empty())
        {
            return std::nullopt;
        }
        return entries_.back().slot;
    }

  private:
    std::vector<Entry> entries_;
};

class SearchTest : public biyos::test::SearchFixture
{
  protected:
    void record()
    {
        choose("recorded", [this](const Lookup &) { return std::make_unique<Recorded>(told_); });
    }

    void dive() { options_.set_string(Option::NodeSelect, "dive"); }

    std::vector<std::uint64_t> visited(std::vector<Step> steps, Offset reach = kFar.reach)
    {
        Scripted explorer(std::move(steps), {.choices = kFar.choices, .reach = reach});
        searched(explorer, kColumns);
        return explorer.seen().visited;
    }

    Result solved(const Knapsack &knapsack)
    {
        Greedy greedy(knapsack, true);
        return searched(greedy, kItems);
    }

    Told told_;
};

void expect_claimed(const Result &result, std::uint64_t source)
{
    SCOPED_TRACE(source);
    expect(result, TerminationStatus::NotSolved, Claim::None);
    ASSERT_TRUE(result.tree.incumbent);
    EXPECT_EQ(result.tree.incumbent->objective, kLoose.objective);
    ASSERT_TRUE(result.claimed);
    EXPECT_EQ(result.claimed->source, source);
    EXPECT_EQ(result.claimed->incumbent.objective, kClose.objective);
    EXPECT_EQ(result.claimed->report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claimed->report.claim, Claim::Local);
}

}

TEST_F(SearchTest, Knapsack)
{
    allow(kHalfGap);
    for (unsigned seed = 1; seed <= kInstances; ++seed)
    {
        const Knapsack knapsack = knapsack_of(seed);
        const Result result = solved(knapsack);
        expect(result, TerminationStatus::Optimal, Claim::Global);
        ASSERT_TRUE(result.tree.incumbent);
        EXPECT_EQ(result.tree.incumbent->objective, enumerated(knapsack));
        EXPECT_LE(result.tree.proven, result.tree.incumbent->objective);
        EXPECT_EQ(solved(knapsack).tree.nodes, result.tree.nodes);
    }
}

TEST_F(SearchTest, Converged)
{
    const Result result =
        scripted({{bounded(9.0), 2}, {bounded(10.0, kFound), 0}, {bounded(9.0), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.nodes, 2);
    EXPECT_EQ(result.tree.open, 1);
}

TEST_F(SearchTest, Selection)
{
    const Candidate found{.objective = 9.0, .converged = true};
    const Result result = scripted({{bounded(0.0), 2},
                                    {unresolved(), 0},
                                    {bounded(8.0), 2},
                                    {bounded(9.0, found), 0},
                                    {bounded(8.0), 0}});
    expect(result, TerminationStatus::LocallySolved, Claim::Local);
    EXPECT_EQ(result.tree.nodes, 4);
    EXPECT_EQ(result.tree.bound, 0.0);
}

TEST_F(SearchTest, Deferred)
{
    choose("stack", [](const Lookup &) { return std::make_unique<Stack>(); });
    const Result result = scripted({{bounded(0.0), 2},
                                    {bounded(9.8), 0},
                                    {bounded(9.5), 2},
                                    {bounded(9.5), 0},
                                    {bounded(10.0, kFound), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    EXPECT_EQ(result.tree.nodes, 4);
    EXPECT_EQ(result.tree.proven, 9.5);
}

TEST_F(SearchTest, Estimates)
{
    record();
    scripted({{bounded(0.0), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    const std::vector<Entry> &entries = told_.entries;
    ASSERT_EQ(entries.size(), 3U);
    EXPECT_EQ(entries[0].estimate, -kInfinity);
    EXPECT_EQ(entries[1].estimate, 7.0);
    EXPECT_EQ(entries[2].estimate, 8.0);
}

TEST_F(SearchTest, Depths)
{
    record();
    Scripted explorer({{infeasible(true), 0}}, {.choices = 2, .reach = 5});
    searched(explorer, kColumns);
    ASSERT_TRUE(told_.depths);
    EXPECT_EQ(told_.depths->choices, 2);
    EXPECT_EQ(told_.depths->reach, 5);
}

TEST_F(SearchTest, Parents)
{
    record();
    scripted({{bounded(0.0), 2}, {infeasible(true), 0}, {bounded(1.0), 1}, {infeasible(true), 0}});
    const std::vector<Entry> &entries = told_.entries;
    ASSERT_EQ(entries.size(), 4U);
    EXPECT_EQ(entries[0].parent, -1);
    EXPECT_EQ(entries[1].parent, entries[0].slot);
    EXPECT_EQ(entries[2].parent, entries[0].slot);
    EXPECT_EQ(entries[3].parent, entries[2].slot);
}

TEST_F(SearchTest, Incumbents)
{
    record();
    scripted({{bounded(0.0), 2}, {bounded(1.0, kFound), 0}, {infeasible(true), 0}});
    EXPECT_EQ(told_.incumbents, (std::vector<Real>{kInfinity, kInfinity, kFound.objective}));
}

TEST_F(SearchTest, Slots)
{
    record();
    Halving explorer(kDepth, 0.0);
    const Result result = searched(explorer, kDepth);
    EXPECT_EQ(result.tree.nodes, (2 << kDepth) - 1);
    EXPECT_LE((std::ranges::max)(told_.entries, {}, &Entry::slot).slot, 2 * kDepth);
}

TEST_F(SearchTest, Leaf)
{
    dive();
    options_.set_int(Option::NodeLimit, kDepth + 1);
    Halving explorer(kDepth, 0.1, kFound);
    const Result result = searched(explorer, kDepth);
    EXPECT_EQ(result.tree.nodes, kDepth + 1);
    ASSERT_TRUE(result.tree.incumbent);
    EXPECT_EQ(result.tree.incumbent->objective, kFound.objective);
}

TEST_F(SearchTest, Sibling)
{
    dive();
    const std::vector<Step> steps{{bounded(0.0), 2},
                                  {bounded(4.0), 2},
                                  {bounded(1.0), 0},
                                  {infeasible(true), 0},
                                  {bounded(5.0, kFound), 0}};
    EXPECT_EQ(visited(steps), (std::vector<std::uint64_t>{0, 1, 3, 4, 2}));
}

TEST_F(SearchTest, Refuted)
{
    dive();
    const std::vector<Step> steps{{bounded(0.0), 2},
                                  {bounded(4.0), 2},
                                  {bounded(5.0), 2},
                                  {bounded(6.0), 2},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0}};
    EXPECT_EQ(visited(steps), (std::vector<std::uint64_t>{0, 1, 3, 5, 6, 2, 7, 8, 4}));
}

TEST_F(SearchTest, End)
{
    dive();
    const std::vector<Step> steps{{bounded(0.0), 2},
                                  {bounded(4.0), 2},
                                  {infeasible(true), 0},
                                  {bounded(5.0), 2},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0}};
    EXPECT_EQ(visited(steps), (std::vector<std::uint64_t>{0, 1, 3, 5, 6, 2, 4}));
    EXPECT_EQ(visited(steps, 2), (std::vector<std::uint64_t>{0, 1, 3, 2, 4, 5, 6}));
}

TEST_F(SearchTest, Resumed)
{
    dive();
    const std::vector<Step> steps{{bounded(0.0), 2},
                                  {infeasible(true), 0},
                                  {bounded(0.0), 2},
                                  {bounded(5.0), 2},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0},
                                  {infeasible(true), 0}};
    EXPECT_EQ(visited(steps, 1), (std::vector<std::uint64_t>{0, 1, 2, 3, 5, 6, 4}));
}

TEST(CandidateTest, Order)
{
    const Candidate converged{.objective = 1.0, .converged = true};
    const Candidate loose{.objective = 1.0, .converged = false};
    const Candidate lower{.objective = 0.5, .converged = false};
    EXPECT_TRUE(better(converged, loose));
    EXPECT_FALSE(better(loose, converged));
    EXPECT_FALSE(better(converged, converged));
    EXPECT_TRUE(better(lower, converged));
    EXPECT_FALSE(better(converged, lower));
}

TEST_F(SearchTest, Tie)
{
    const Result result =
        scripted({{bounded(0.0), 2}, {bounded(10.0, kFound), 0}, {bounded(10.0, kFound), 0}});
    EXPECT_EQ(result.source, 1U);
}

TEST_F(SearchTest, TieConverged)
{
    const Result later =
        scripted({{bounded(0.0), 2}, {bounded(9.5, kLoose), 0}, {bounded(9.5, kFound), 0}});
    EXPECT_EQ(later.source, 2U);
    EXPECT_EQ(later.report.claim, Claim::Global);
    const Result sooner =
        scripted({{bounded(0.0), 2}, {bounded(9.5, kFound), 0}, {bounded(9.5, kLoose), 0}});
    EXPECT_EQ(sooner.source, 1U);
}

TEST_F(SearchTest, Claimed)
{
    const std::vector<Step> later{{estimated(0.0), 2},
                                  {estimated(9.5, kLoose), 0},
                                  {estimated(9.5, kClose), 0}};
    const std::vector<Step> sooner{{estimated(0.0), 2},
                                   {estimated(9.5, kClose), 0},
                                   {estimated(9.5, kLoose), 0}};
    const std::vector<Step> together{{claimed(estimated(9.5, kLoose), kClose.objective), 0}};
    expect_claimed(scripted(later), 2);
    expect_claimed(scripted(sooner), 1);
    expect_claimed(scripted(together), 0);
}

TEST_F(SearchTest, Unclaimed)
{
    EXPECT_FALSE(scripted({{estimated(9.5, kLoose), 0}}).claimed);
    EXPECT_FALSE(scripted({{estimated(9.5, kFound), 0}}).claimed);
    EXPECT_FALSE(scripted({{claimed(estimated(9.5, kLoose), kBeyond.objective), 0}}).claimed);
}

TEST_F(SearchTest, Lowest)
{
    const Candidate higher{.objective = kClose.objective + 0.25, .converged = true};
    const std::vector<Step> steps{{estimated(0.0), 2},
                                  {claimed(estimated(9.5, kLoose), kClose.objective), 0},
                                  {estimated(9.5, higher), 0}};
    expect_claimed(scripted(steps), 1);
}

TEST_F(SearchTest, ClaimedFinite)
{
    for (const Real objective : {kNaN, -kInfinity, kInfinity})
    {
        const std::vector<Step> steps{{estimated(0.0), 2},
                                      {claimed(estimated(9.5, kLoose), objective), 0},
                                      {estimated(9.5, kClose), 0}};
        expect_claimed(scripted(steps), 2);
    }
}

TEST_F(SearchTest, Drift)
{
    const Candidate lower{.objective = kLoose.objective - 0.8, .converged = false};
    Scripted explorer({{estimated(0.0), 2},
                       {estimated(9.5, kClose), 0},
                       {estimated(1.0), 2},
                       {estimated(9.5, kLoose), 0},
                       {estimated(9.0, lower), 0}});
    const Result result = searched(explorer, kColumns);
    EXPECT_EQ(explorer.seen().accepted, (std::vector<std::uint64_t>{1, 3, 4}));
    EXPECT_EQ(explorer.seen().held, (std::vector<std::uint64_t>{1}));
    EXPECT_EQ(result.source, 4U);
    EXPECT_FALSE(result.claimed);
}

TEST_F(SearchTest, Proof)
{
    const Result result = scripted({{claimed(bounded(9.2, kLoose), kClose.objective), 0}});
    expect(result, TerminationStatus::Optimal, Claim::Global);
    ASSERT_TRUE(result.claimed);
    EXPECT_EQ(result.claimed->report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(result.claimed->report.claim, Claim::Local);
}

TEST_F(SearchTest, Limited)
{
    options_.set_int(Option::NodeLimit, 1);
    const Result result = scripted({{claimed(estimated(0.0, kLoose), kClose.objective), 2}});
    expect(result, TerminationStatus::NodeLimit, Claim::None);
    ASSERT_TRUE(result.claimed);
    EXPECT_EQ(result.claimed->report.status, TerminationStatus::NodeLimit);
    EXPECT_EQ(result.claimed->report.claim, Claim::Local);
}

TEST_F(SearchTest, Open)
{
    const std::vector<Step> steps{{estimated(9.2), 2},
                                  {claimed(estimated(9.5, kLoose), kClose.objective), 0},
                                  {estimated(9.5), 0}};
    const Result result = scripted(steps);
    EXPECT_EQ(result.tree.open, 1);
    expect_claimed(result, 1);
    options_.set_int(Option::NodeLimit, 2);
    const Result limited = scripted(steps);
    EXPECT_EQ(limited.tree.open, 1);
    ASSERT_TRUE(limited.claimed);
    EXPECT_EQ(limited.claimed->report.status, TerminationStatus::NodeLimit);
    EXPECT_EQ(limited.claimed->report.claim, Claim::Local);
}

TEST_F(SearchTest, Beside)
{
    std::vector<Step> steps{{estimated(0.0), 2},
                            {estimated(4.0, kLoose), 2},
                            {estimated(9.2), 0},
                            {estimated(9.5), 0},
                            {estimated(8.0), 2},
                            {estimated(8.5), 0},
                            {estimated(8.8), 0}};
    Scripted plain(steps);
    const Result alone = searched(plain, kColumns);
    steps[1].evaluation.claimed = kClose;
    Scripted explorer(steps);
    const Result result = searched(explorer, kColumns);
    EXPECT_EQ(explorer.seen().held, (std::vector<std::uint64_t>{1}));
    EXPECT_EQ(explorer.seen().visited, plain.seen().visited);
    EXPECT_EQ(explorer.seen().incumbents, plain.seen().incumbents);
    EXPECT_EQ(result.tree.nodes, alone.tree.nodes);
    EXPECT_EQ(result.tree.bound, alone.tree.bound);
    EXPECT_EQ(result.source, alone.source);
}

TEST_F(SearchTest, NotFinite)
{
    for (const Real objective : {kNaN, -kInfinity, kInfinity})
    {
        const Candidate refused{.objective = objective, .converged = true};
        const Result result =
            scripted({{bounded(0.0), 2}, {bounded(9.5, refused), 0}, {bounded(9.5, kFound), 0}});
        expect(result, TerminationStatus::Optimal, Claim::Global);
        EXPECT_EQ(result.source, 2U);
        EXPECT_EQ(result.tree.proven, 9.5);
    }
}

TEST_F(SearchTest, Timed)
{
    scripted({{bounded(0.0), 2}, {infeasible(true), 0}, {infeasible(true), 0}});
    const std::span<const TimingTree::Node> nodes = timings_.nodes();
    ASSERT_FALSE(nodes.empty());
    EXPECT_EQ(nodes[0].name, "search");
    EXPECT_EQ(nodes[0].count, 1);
    const auto select = std::ranges::find(nodes, "select", &TimingTree::Node::name);
    ASSERT_NE(select, nodes.end());
    EXPECT_EQ(select->parent, 0U);
    EXPECT_EQ(select->count, 3);
    const auto stopping = std::ranges::find(nodes, "stopping", &TimingTree::Node::name);
    ASSERT_NE(stopping, nodes.end());
    EXPECT_EQ(stopping->parent, 0U);
    EXPECT_EQ(stopping->count, 4);
}

TEST_F(SearchTest, Seen)
{
    Scripted explorer({{estimated(2.0), 1}, {bounded(3.0, kFound), 1}, {bounded(4.0, kFound), 0}});
    searched(explorer, kColumns);
    const Seen &seen = explorer.seen();
    EXPECT_EQ(seen.incumbents, (std::vector<Real>{kInfinity, kInfinity, kFound.objective}));
    EXPECT_EQ(seen.accepted, (std::vector<std::uint64_t>{1}));
    ASSERT_EQ(seen.bounds.size(), 3U);
    EXPECT_EQ(seen.bounds[0].pruning, 2.0);
    EXPECT_EQ(seen.bounds[0].proven, -kInfinity);
    EXPECT_EQ(seen.bounds[1].pruning, 3.0);
    EXPECT_EQ(seen.bounds[1].proven, 3.0);
    EXPECT_EQ(seen.bounds[2].pruning, 4.0);
    EXPECT_EQ(seen.bounds[2].proven, 4.0);
}

TEST_F(SearchTest, Unrooted)
{
    Scripted explorer({});
    const Result result = explored(explorer, std::nullopt);
    expect(result, TerminationStatus::Infeasible, Claim::Global);
    EXPECT_EQ(result.tree.nodes, 0);
    EXPECT_TRUE(explorer.seen().incumbents.empty());
}
