#include "linalg/shelves/shelves.hpp"

#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "symbolic/cases.hpp"

#include <gtest/gtest.h>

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
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Room;
using biyos::linalg::numeric::Split;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::Entry;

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

Tree analysed(Index order, const std::vector<Entry> &entries)
{
    Env env;
    TimingTree tree;
    return biyos::linalg::symbolic::analyse(biyos::test::assemble(order, entries).pattern(),
                                            biyos::test::natural_of(order),
                                            Settings{.nemin = 1, .slack = 0.0},
                                            Timing{env.stream(), tree});
}

Room reserved(const Tree &tree, std::size_t lanes)
{
    Pool pool(lanes);
    Shelves shelves(Threads{.pool = pool, .count = lanes, .grain = kGrain});
    shelves.analyse(tree, Threshold());
    return shelves.reserved();
}

}

TEST(ReserveTest, Lanes)
{
    const Tree tree = analysed(kOrder, bordered());
    ASSERT_EQ(tree.nodes.size(), std::size_t{kBlocks + 1});
    ASSERT_EQ(Split(tree.nodes, kGrain).tasks(), kTasks);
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
    ASSERT_EQ(Split(tree.nodes, kGrain).tasks(), kTasks);
    EXPECT_EQ(reserved(tree, 1).stack, kTop);
    EXPECT_EQ(reserved(tree, 2).stack, kTop + kPeak);
}
