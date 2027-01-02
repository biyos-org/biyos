#include "linalg/quotient/externals.hpp"

#include "core/numbers.hpp"
#include "graphs.hpp"
#include "linalg/quotient/estimates.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/quotient/groups.hpp"
#include "linalg/quotient/marks.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::Offset;
using biyos::linalg::quotient::cheaper;
using biyos::linalg::quotient::Estimates;
using biyos::linalg::quotient::Externals;
using biyos::linalg::quotient::Graph;
using biyos::linalg::quotient::Groups;
using biyos::linalg::quotient::Marks;
using biyos::linalg::quotient::Side;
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
        inside.prepare(kSize);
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

    Offset add(const Nodes &nodes)
    {
        externals.renew();
        for (const Index node : nodes)
        {
            inside.set(node);
        }
        Offset reads = 0;
        for (const Index node : nodes)
        {
            reads += externals.add(graph, groups, inside, node);
        }
        return reads;
    }

    Side cheaper_of(const Nodes &waiting, Index pivot)
    {
        Estimates estimates;
        estimates.prepare(kSize);
        for (const Index node : waiting)
        {
            estimates.touch(node, {.element = pivot});
        }
        inside.renew();
        inside.set(pivot);
        return cheaper(graph, estimates, inside, pivot);
    }

    const Links links{{4, 0}, {4, 1}, {4, 2}, {5, 1}, {5, 2}, {5, 3}, {6, 3}, {7, 4}, {7, 5}};
    Graph graph = loaded(linked(kSize, links), kSize);
    Groups groups;
    Marks inside;
    Externals externals;
};

}

TEST_F(ExternalTest, Subtract)
{
    EXPECT_EQ(subtract({0, 1}), 3);
    EXPECT_EQ(externals.of(4), 2);
    EXPECT_EQ(externals.of(5), 3);
}

TEST_F(ExternalTest, Add)
{
    EXPECT_EQ(add({0, 1}), 6);
    EXPECT_EQ(externals.of(4), 2);
    EXPECT_EQ(externals.of(5), 3);
}

TEST_F(ExternalTest, AddPivot)
{
    inside.set(5);
    EXPECT_EQ(add({1, 3}), 4);
    EXPECT_EQ(externals.of(4), 3);
    EXPECT_EQ(externals.of(6), 0);
}

TEST_F(ExternalTest, AddAbsorbed)
{
    graph.absorb(4, 5);
    EXPECT_EQ(add({0, 1}), 3);
}

TEST_F(ExternalTest, Cheaper)
{
    EXPECT_EQ(cheaper_of({3}, 5), Side::Elements);
    EXPECT_EQ(cheaper_of({1, 3}, 5), Side::Elements);
    EXPECT_EQ(cheaper_of({1, 2, 3}, 5), Side::Nodes);
    EXPECT_EQ(cheaper_of({3}, 6), Side::Nodes);
}

TEST_F(ExternalTest, CheaperAbsorbed)
{
    graph.absorb(4, 5);
    EXPECT_EQ(cheaper_of({1, 2, 3}, 5), Side::Elements);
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
