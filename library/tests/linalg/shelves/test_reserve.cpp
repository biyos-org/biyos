#include "linalg/shelves/shelves.hpp"

#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "graphs.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "symbolic/blocks.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Offset;
using biyos::Pool;
using biyos::Timing;
using biyos::TimingTree;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Budget;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Split;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::Entry;
using biyos::test::kUnmerged;
using biyos::test::with_blocks;

constexpr Index kBlocks = 8;
constexpr Index kBlock = 4;
constexpr Index kOrder = kBlocks * kBlock + 1;
constexpr Offset kGrain = 15;
constexpr Index kTasks = kBlocks / 2;
constexpr Offset kFront = Offset{kBlock + 1} * (kBlock + 1);
constexpr Offset kPeak = kFront + 1;
constexpr Offset kHeld = 2;
constexpr Index kDense = 10;
constexpr Offset kTop = Offset{kDense} * kDense;
constexpr Index kLeaves = 8;
constexpr Index kCenter = 8;
constexpr Offset kLeaf = Offset{kCenter + 1} * (kCenter + 1);
constexpr Offset kRoot = Offset{kCenter} * kCenter;
constexpr Index kSide = 40;
constexpr Offset kCoarse = 10000;
constexpr std::array<std::size_t, 4> kLanes{1, 2, 4, 8};

std::vector<Entry> bordered()
{
    std::vector<Entry> entries;
    for (Index first = 0; first < kOrder - 1; first += kBlock)
    {
        for (Index j = first; j < first + kBlock; ++j)
        {
            for (Index i = j; i < first + kBlock; ++i)
            {
                entries.push_back({i, j, 1.0});
            }
            entries.push_back({kOrder - 1, j, 1.0});
        }
    }
    entries.push_back({kOrder - 1, kOrder - 1, 1.0});
    return entries;
}

std::vector<Entry> beside(Index dense)
{
    std::vector<Entry> entries = bordered();
    for (Index j = kOrder; j < kOrder + dense; ++j)
    {
        for (Index i = j; i < kOrder + dense; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    return entries;
}

std::vector<Entry> star()
{
    std::vector<Entry> entries;
    for (Index leaf = 0; leaf < kLeaves; ++leaf)
    {
        entries.push_back({leaf, leaf, 1.0});
        for (Index i = kLeaves; i < kLeaves + kCenter; ++i)
        {
            entries.push_back({i, leaf, 1.0});
        }
    }
    for (Index j = kLeaves; j < kLeaves + kCenter; ++j)
    {
        for (Index i = j; i < kLeaves + kCenter; ++i)
        {
            entries.push_back({i, j, 1.0});
        }
    }
    return entries;
}

Tree analysed(const Pattern &pattern, const Permutation &order)
{
    Env env;
    TimingTree tree;
    return biyos::linalg::symbolic::analyse(pattern,
                                            order,
                                            Settings{.costs = kUnmerged, .slack = 0.0},
                                            Timing{env.stream(), tree});
}

Tree analysed(Index order, const std::vector<Entry> &entries)
{
    return analysed(biyos::test::assemble(order, entries).pattern(),
                    biyos::test::natural_of(order));
}

Room reserved(const Tree &tree, std::size_t lanes, Offset grain = kGrain)
{
    Pool pool(lanes);
    Shelves shelves(Threads{.pool = pool, .count = lanes, .grain = grain});
    shelves.analyse(tree, Threshold());
    return shelves.reserved();
}

Offset summed(const Tree &tree, Offset grain)
{
    Offset sum = 0;
    for (const Budget &budget :
         biyos::linalg::numeric::budgets_of(tree, Split(tree.nodes, tree.flops, grain)))
    {
        sum += budget.room().stack;
    }
    return sum;
}

void expect_bounded(const Tree &tree, Offset grain)
{
    const Offset bound = summed(tree, grain);
    for (const std::size_t lanes : kLanes)
    {
        const Room room = reserved(tree, lanes, grain);
        EXPECT_LE(room.stack + room.held, bound) << lanes << " lanes";
    }
}

}

TEST(ReserveTest, Lanes)
{
    const Tree tree = analysed(kOrder, bordered());
    ASSERT_EQ(tree.nodes.size(), std::size_t{kBlocks + 1});
    ASSERT_EQ(Split(tree.nodes, tree.flops, kGrain).tasks(), kTasks);
    EXPECT_EQ(reserved(tree, 1).stack, kPeak);
    EXPECT_EQ(reserved(tree, 2).stack, 2 * kPeak);
    EXPECT_EQ(reserved(tree, 1).held, kTasks * kHeld);
}

TEST(ReserveTest, Idle)
{
    const Tree tree = analysed(kOrder, bordered());
    const Room busy = reserved(tree, kTasks);
    const Room idle = reserved(tree, 2 * kTasks);
    EXPECT_EQ(idle.stack, busy.stack);
    EXPECT_EQ(idle.held, busy.held);
}

TEST(ReserveTest, Top)
{
    const Tree tree = analysed(kOrder + kDense, beside(kDense));
    ASSERT_EQ(Split(tree.nodes, tree.flops, kGrain).tasks(), kTasks);
    EXPECT_EQ(reserved(tree, 1).stack, kTop);
    EXPECT_EQ(reserved(tree, 2).stack, kTop + kPeak);
}

TEST(ReserveTest, Grid)
{
    const Pattern pattern = biyos::test::grid(kSide);
    const Tree tree = analysed(pattern, biyos::test::amd_of(pattern));
    ASSERT_GT(Split(tree.nodes, tree.flops, kCoarse).tasks(), 1);
    expect_bounded(tree, kCoarse);
}

TEST(ReserveTest, Star)
{
    const Tree tree = with_blocks(analysed(kLeaves + kCenter, star()));
    ASSERT_EQ(Split(tree.nodes, tree.flops, kGrain).tasks(), kLeaves);
    ASSERT_EQ(summed(tree, kGrain), kLeaves * kLeaf + kRoot);
    expect_bounded(tree, kGrain);
    EXPECT_EQ(reserved(tree, 1).stack, kLeaf);
    EXPECT_EQ(reserved(tree, 1).held, kLeaves * kRoot);
    EXPECT_EQ(reserved(tree, 2).stack, 2 * kLeaf);
    EXPECT_EQ(reserved(tree, 4).stack, kLeaves * kLeaf + kRoot);
    EXPECT_EQ(reserved(tree, 4).held, 0);
}
