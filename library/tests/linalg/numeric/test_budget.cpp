#include "linalg/numeric/budget.hpp"

#include "linalg/numeric/split.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "symbolic/blocks.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Matrix;
using biyos::linalg::numeric::Budget;
using biyos::linalg::numeric::budgets_of;
using biyos::linalg::numeric::fits;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Split;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::assemble;
using biyos::test::Entry;
using biyos::test::kUnmerged;
using biyos::test::natural_of;
using biyos::test::with_blocks;

constexpr Index kLeaves = 10;
constexpr Index kRows = 10;
constexpr Index kOrder = kLeaves + kRows;
constexpr Index kDiagonal = 100;
constexpr Offset kLargest = (std::numeric_limits<Offset>::max)();
constexpr Room kRoom{.values = 10, .rows = 6, .stack = 8, .held = 0, .front = 3};

Tree postponed(const Matrix &a, double slack)
{
    Env env;
    TimingTree tree;
    const Index n = a.pattern().size();
    return biyos::linalg::symbolic::analyse(a.pattern(),
                                            natural_of(n),
                                            Settings{.costs = kUnmerged, .slack = slack},
                                            Timing{env.stream(), tree});
}

Tree analysed(const Matrix &a, double slack)
{
    return with_blocks(postponed(a, slack));
}

Matrix pointed()
{
    return assemble(4,
                    {{0, 0, 1.0},
                     {1, 1, 1.0},
                     {2, 2, 1.0},
                     {3, 3, 1.0},
                     {3, 0, 1.0},
                     {3, 1, 1.0},
                     {3, 2, 1.0}});
}

Tree arrow(double slack)
{
    return analysed(pointed(), slack);
}

Tree consumed()
{
    return analysed(assemble(6,
                             {{0, 0, 1.0},
                              {2, 0, 1.0},
                              {5, 0, 1.0},
                              {1, 1, 1.0},
                              {2, 1, 1.0},
                              {5, 1, 1.0},
                              {2, 2, 1.0},
                              {5, 2, 1.0},
                              {3, 3, 1.0},
                              {4, 3, 1.0},
                              {5, 3, 1.0},
                              {4, 4, 1.0},
                              {5, 4, 1.0},
                              {5, 5, 1.0}}),
                    0.0);
}

Tree star(double slack)
{
    std::vector<Entry> entries;
    for (Index i = 0; i < kLeaves; ++i)
    {
        entries.push_back({i, i, 1.0});
        for (Index r = kLeaves; r < kOrder; ++r)
        {
            entries.push_back({r, i, 1.0});
        }
    }
    for (Index j = kLeaves; j < kOrder; ++j)
    {
        for (Index i = j; i < kOrder; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    return analysed(assemble(kOrder, entries), slack);
}

Tree diagonal()
{
    std::vector<Entry> entries;
    for (Index i = 0; i < kDiagonal; ++i)
    {
        entries.push_back({i, i, 1.0});
    }
    return analysed(assemble(kDiagonal, entries), 0.0);
}

Tree dense()
{
    return analysed(
        assemble(3, {{0, 0, 1.0}, {1, 0, 1.0}, {2, 0, 1.0}, {1, 1, 1.0}, {2, 1, 1.0}, {2, 2, 1.0}}),
        0.0);
}

Budget whole(const Tree &tree)
{
    return budgets_of(tree, Split(tree.nodes, tree.flops, kLargest)).back();
}

bool same(const Room &a, const Room &b)
{
    return a.values == b.values && a.rows == b.rows && a.stack == b.stack && a.held == b.held &&
           a.front == b.front;
}

}

TEST(BudgetTest, Empty)
{
    EXPECT_TRUE(same(Budget().room(), Room{}));
    EXPECT_TRUE(same(whole(analysed(assemble(0, {}), 0.2)).room(), Room{}));
}

TEST(BudgetTest, Room)
{
    const Tree tree = arrow(0.0);
    EXPECT_TRUE(
        same(whole(tree).room(), Room{.values = 7, .rows = 7, .stack = 6, .held = 0, .front = 2}));
    const Tree spare = arrow(0.5);
    EXPECT_TRUE(same(whole(spare).room(),
                     Room{.values = 11, .rows = 11, .stack = 9, .held = 0, .front = 3}));
}

TEST(BudgetTest, Pending)
{
    const Tree tree = postponed(pointed(), 0.0);
    EXPECT_TRUE(
        same(whole(tree).room(), Room{.values = 7, .rows = 7, .stack = 2, .held = 0, .front = 2}));
    const std::vector<Budget> budgets = budgets_of(tree, Split(tree.nodes, tree.flops, 1));
    ASSERT_GT(budgets.size(), 1U);
    EXPECT_EQ(budgets.front().room().stack, 2);
    EXPECT_EQ(budgets.front().room().held, 0);
}

TEST(BudgetTest, Fits)
{
    EXPECT_TRUE(fits(kRoom, kRoom));
    EXPECT_TRUE(fits(Room{}, kRoom));
    EXPECT_FALSE(fits({.values = 11, .rows = 6, .stack = 8, .held = 0, .front = 3}, kRoom));
    EXPECT_FALSE(fits({.values = 10, .rows = 7, .stack = 8, .held = 0, .front = 3}, kRoom));
    EXPECT_FALSE(fits({.values = 10, .rows = 6, .stack = 9, .held = 0, .front = 3}, kRoom));
    EXPECT_FALSE(fits({.values = 10, .rows = 6, .stack = 8, .held = 0, .front = 4}, kRoom));
    EXPECT_FALSE(fits({.values = 10, .rows = 6, .stack = 8, .held = 1, .front = 3}, kRoom));
}

TEST(BudgetTest, Grow)
{
    Budget budget = whole(arrow(0.5));
    const Room room = budget.room();
    budget.grow(room);
    EXPECT_TRUE(same(budget.room(), room));
    budget.grow({.values = 12, .rows = 0, .stack = 0, .held = 0, .front = 0});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 16, .rows = 11, .stack = 9, .held = 0, .front = 3}));
    budget.grow({.values = 0, .rows = 30, .stack = 10, .held = 0, .front = 9});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 16, .rows = 30, .stack = 16, .held = 0, .front = 9}));
}

TEST(BudgetTest, Zero)
{
    Budget budget = whole(arrow(0.0));
    budget.grow({.values = 8, .rows = 7, .stack = 6, .held = 0, .front = 2});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 14, .rows = 7, .stack = 6, .held = 0, .front = 2}));
}

TEST(BudgetTest, Peak)
{
    Budget budget = whole(arrow(0.0));
    budget.grow({.values = 4, .rows = 4, .stack = 7, .held = 0, .front = 3});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 7, .rows = 7, .stack = 12, .held = 0, .front = 4}));
}

TEST(BudgetTest, Ahead)
{
    Budget budget = whole(arrow(0.0));
    budget.grow({.values = 9, .rows = 8, .stack = 6, .held = 0, .front = 2});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 14, .rows = 14, .stack = 6, .held = 0, .front = 2}));
}

TEST(BudgetTest, Excess)
{
    Budget budget = whole(arrow(0.0));
    budget.grow({.values = 5, .rows = 5, .stack = 7, .held = 0, .front = 2});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 7, .rows = 7, .stack = 12, .held = 0, .front = 2}));
}

TEST(BudgetTest, First)
{
    Budget budget = whole(diagonal());
    const Room room{.values = kDiagonal, .rows = kDiagonal, .stack = 1, .held = 0, .front = 1};
    ASSERT_TRUE(same(budget.room(), room));
    budget.grow({.values = 2, .rows = 2, .stack = 3, .held = 0, .front = 2});
    EXPECT_TRUE(
        same(budget.room(),
             Room{.values = kDiagonal, .rows = kDiagonal, .stack = 3, .held = 0, .front = 2}));
    budget.grow({.values = kDiagonal + 1, .rows = 0, .stack = 0, .held = 0, .front = 0});
    EXPECT_EQ(budget.room().values, 2 * kDiagonal);
}

TEST(BudgetTest, Siblings)
{
    const Tree tree = star(0.2);
    ASSERT_GT(tree.statistics.stack, Offset{kOrder} * kOrder);
    EXPECT_EQ(whole(tree).room().stack, tree.statistics.stack);
}

TEST(BudgetTest, Beyond)
{
    const Tree tree = star(0.2);
    const Offset peak = tree.statistics.stack;
    ASSERT_GT(peak, Offset{kOrder} * kOrder);
    Budget budget = whole(tree);
    budget.grow({.values = 0, .rows = 0, .stack = peak + 10, .held = 0, .front = 0});
    EXPECT_EQ(budget.room().stack, 2 * peak);
    budget.grow({.values = 0, .rows = 0, .stack = peak + 15, .held = 0, .front = 0});
    EXPECT_EQ(budget.room().stack, 2 * peak);
    budget.grow({.values = 0, .rows = 0, .stack = 2 * peak + 1, .held = 0, .front = 0});
    EXPECT_EQ(budget.room().stack, 4 * peak);
}

TEST(BudgetTest, Columns)
{
    const Tree tree = dense();
    ASSERT_EQ(tree.nodes.size(), 1U);
    EXPECT_TRUE(
        same(whole(tree).room(), Room{.values = 9, .rows = 3, .stack = 9, .held = 0, .front = 3}));
}

TEST(BudgetTest, Cap)
{
    EXPECT_TRUE(same(whole(arrow(1e300)).room(),
                     Room{.values = 16, .rows = 16, .stack = 16, .held = 0, .front = 4}));
    Budget budget = whole(arrow(1.0));
    budget.grow({.values = 0, .rows = 0, .stack = 13, .held = 0, .front = 4});
    EXPECT_TRUE(
        same(budget.room(), Room{.values = 14, .rows = 14, .stack = 16, .held = 0, .front = 4}));
    budget.grow({.values = 0, .rows = 0, .stack = 17, .held = 0, .front = 4});
    EXPECT_EQ(budget.room().stack, Offset{32});
    Budget spare = whole(arrow(0.5));
    spare.grow({.values = 0, .rows = 0, .stack = 0, .held = 0, .front = 4});
    EXPECT_EQ(spare.room().front, 4);
}

TEST(BudgetTest, Ceiling)
{
    const Tree tree = star(0.0);
    ASSERT_EQ(tree.nodes.size(), 11U);
    Budget budget = whole(tree);
    ASSERT_EQ(budget.room().values, Offset{210});
    ASSERT_EQ(budget.room().rows, Offset{120});
    budget.grow({.values = 211, .rows = 121, .stack = 0, .held = 0, .front = 0});
    EXPECT_EQ(budget.room().values, Offset{kOrder} * kOrder);
    EXPECT_EQ(budget.room().rows, Offset{kOrder} * 11);
}

TEST(BudgetTest, Geometric)
{
    Budget budget = whole(arrow(0.0));
    for (const Offset stack : {12, 16, 32, 64})
    {
        budget.grow(
            {.values = 0, .rows = 0, .stack = budget.room().stack + 1, .held = 0, .front = 0});
        EXPECT_EQ(budget.room().stack, stack);
    }
}

TEST(BudgetTest, Large)
{
    constexpr Index kMost = (std::numeric_limits<Index>::max)();
    Budget budget = whole(arrow(0.0));
    budget.grow({.values = kLargest, .rows = 0, .stack = 0, .held = 0, .front = kMost});
    EXPECT_TRUE(same(budget.room(),
                     Room{.values = kLargest, .rows = 7, .stack = 6, .held = 0, .front = kMost}));
}

TEST(BudgetTest, Shelves)
{
    const Tree tree = star(0.0);
    const Split split(tree.nodes, tree.flops, 30);
    ASSERT_EQ(split.tasks(), kLeaves / 2);
    const std::vector<Budget> budgets = budgets_of(tree, split);
    ASSERT_EQ(budgets.size(), to_size(split.top()) + 1);
    for (Index task = 0; task < split.tasks(); ++task)
    {
        EXPECT_TRUE(same(budgets[to_size(task)].room(),
                         Room{.values = 22, .rows = 22, .stack = 221, .held = 200, .front = 11}));
    }
    EXPECT_TRUE(same(budgets.back().room(),
                     Room{.values = 100, .rows = 10, .stack = 100, .held = 0, .front = 10}));
}

TEST(BudgetTest, Held)
{
    const Tree tree = star(0.0);
    std::vector<Budget> budgets = budgets_of(tree, Split(tree.nodes, tree.flops, 30));
    Budget &task = budgets.front();
    const Room room = task.room();
    const Offset held = room.held + 1;
    task.grow({.values = 0, .rows = 0, .stack = held, .held = held, .front = 0});
    EXPECT_TRUE(
        same(task.room(), Room{.values = 22, .rows = 22, .stack = 221, .held = 221, .front = 11}));
}

TEST(BudgetTest, Spare)
{
    const Tree tree = star(0.5);
    const std::vector<Budget> budgets = budgets_of(tree, Split(tree.nodes, tree.flops, 30));
    EXPECT_EQ(budgets.front().room().held, 300);
}

TEST(BudgetTest, Consumed)
{
    const Tree tree = consumed();
    ASSERT_EQ(tree.nodes.size(), 5U);
    const Split split(tree.nodes, tree.flops, kLargest);
    ASSERT_EQ(split.tasks(), 0);
    const std::vector<Budget> budgets = budgets_of(tree, split);
    ASSERT_EQ(budgets.size(), 1U);
    EXPECT_EQ(budgets.front().room().stack, 13);
}
