#include "linalg/quotient/watches.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::quotient::kNone;
using biyos::linalg::quotient::Watches;

using Nodes = std::vector<Index>;

Nodes taken(Watches &watches, Index node)
{
    Nodes elements;
    for (Index element = watches.take(node); element != kNone; element = watches.after(element))
    {
        elements.push_back(element);
    }
    return elements;
}

}

TEST(WatchTest, Take)
{
    Watches watches;
    watches.prepare(5);
    watches.watch(0, 3);
    watches.watch(1, 4);
    watches.watch(2, 3);
    EXPECT_EQ(taken(watches, 3), (Nodes{2, 0}));
    EXPECT_EQ(taken(watches, 3), Nodes{});
    EXPECT_EQ(taken(watches, 4), (Nodes{1}));
    EXPECT_EQ(taken(watches, 0), Nodes{});
}

TEST(WatchTest, Spare)
{
    Watches watches;
    watches.prepare(6);
    watches.add(0, 3, 5);
    EXPECT_EQ(watches.spare(0), 5);
    watches.take(3);
    watches.watch(0, 4);
    EXPECT_EQ(watches.spare(0), 3);
    EXPECT_EQ(taken(watches, 4), Nodes{0});
}

TEST(WatchTest, MoveSpare)
{
    Watches watches;
    watches.prepare(6);
    watches.add(0, 3, 5);
    watches.move(3, 4);
    EXPECT_EQ(watches.spare(0), 5);
    watches.take(4);
    watches.watch(0, 2);
    EXPECT_EQ(watches.spare(0), 4);
}

TEST(WatchTest, Move)
{
    Watches watches;
    watches.prepare(5);
    watches.watch(0, 3);
    watches.watch(1, 3);
    watches.watch(2, 4);
    watches.move(3, 4);
    EXPECT_EQ(taken(watches, 3), Nodes{});
    EXPECT_EQ(taken(watches, 4), (Nodes{0, 1, 2}));
}

TEST(WatchTest, Clear)
{
    Watches watches;
    watches.prepare(3);
    watches.watch(0, 1);
    watches.watch(1, 2);
    watches.clear();
    EXPECT_EQ(taken(watches, 1), Nodes{});
    EXPECT_EQ(taken(watches, 2), Nodes{});
}
