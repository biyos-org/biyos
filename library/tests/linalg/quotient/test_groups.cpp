#include "linalg/quotient/groups.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::quotient::Groups;
using biyos::linalg::quotient::kNone;

using Nodes = std::vector<Index>;

Nodes members(const Groups &groups, Index node)
{
    Nodes nodes;
    for (Index member = node; member != kNone; member = groups.after(member))
    {
        nodes.push_back(member);
    }
    return nodes;
}

Groups joined()
{
    Groups groups;
    groups.prepare(6);
    groups.join(3, 1);
    groups.join(4, 0);
    groups.join(3, 4);
    return groups;
}

}

TEST(GroupTest, Alone)
{
    Groups groups;
    groups.prepare(2);
    EXPECT_EQ(groups.weight(1), 1);
    EXPECT_EQ(members(groups, 1), Nodes{1});
}

TEST(GroupTest, Join)
{
    const Groups groups = joined();
    EXPECT_EQ(members(groups, 3), (Nodes{3, 1, 4, 0}));
    EXPECT_EQ(groups.weight(3), 4);
    EXPECT_EQ(groups.weight(4), 0);
    EXPECT_EQ(groups.weight(1), 0);
}

TEST(GroupTest, Weigh)
{
    Groups groups = joined();
    groups.weigh(5, Nodes{2, 3, 4});
    EXPECT_EQ(groups.weight(5), 5);
}

TEST(GroupTest, Clear)
{
    Groups groups = joined();
    groups.clear();
    EXPECT_EQ(groups.weight(3), 1);
    EXPECT_EQ(groups.weight(4), 1);
    EXPECT_EQ(members(groups, 3), Nodes{3});
    groups.join(3, 0);
    EXPECT_EQ(members(groups, 3), (Nodes{3, 0}));
}
