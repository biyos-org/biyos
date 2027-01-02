#include "linalg/quotient/externals.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/groups.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::quotient::Externals;
using biyos::linalg::quotient::Graph;
using biyos::linalg::quotient::Groups;
using biyos::linalg::quotient::State;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::loaded;

using Links = std::vector<Link>;
using Nodes = std::vector<Index>;

constexpr Index kSize = 8;
constexpr Index kMerged = 7;

class ExternalTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        externals.prepare(kSize);
        groups.prepare(kSize);
        groups.join(2, kMerged);
        graph.mark(kMerged, State::Merged);
        for (const Index element : {4, 5, 6})
        {
            graph.mark(element, State::Element);
            graph.tidy(element);
            groups.weigh(element, graph.list(element));
        }
        for (const Index node : {0, 1, 2, 3})
        {
            graph.resize(node, 0, static_cast<Index>(graph.list(node).size()));
        }
    }

    Offset subtract(const Nodes &nodes)
    {
        externals.renew();
        Offset reads = 0;
        for (const Index node : nodes)
        {
            reads += externals.subtract(graph, groups, node);
        }
        return reads;
    }

    const Links links{{4, 0}, {4, 1}, {4, 2}, {5, 1}, {5, 2}, {5, 3}, {6, 3}, {7, 4}, {7, 5}};
    Graph graph = loaded(linked(kSize, links), kSize);
    Groups groups;
    Externals externals;
};

}

TEST_F(ExternalTest, Subtract)
{
    EXPECT_EQ(subtract({0, 1}), 3);
    EXPECT_EQ(externals.of(4), 2);
    EXPECT_EQ(externals.of(5), 3);
}

TEST_F(ExternalTest, Renew)
{
    subtract({0, 1, 2});
    EXPECT_EQ(subtract({1, 3}), 4);
    EXPECT_EQ(externals.of(4), 3);
    EXPECT_EQ(externals.of(5), 2);
    EXPECT_EQ(externals.of(6), 0);
}

TEST_F(ExternalTest, Absorbed)
{
    subtract({0});
    graph.absorb(4, 5);
    EXPECT_EQ(subtract({2}), 2);
    EXPECT_EQ(externals.of(4), 3);
    EXPECT_EQ(externals.of(5), 2);
}
