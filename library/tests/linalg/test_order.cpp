#include "linalg/order/amd.hpp"
#include "linalg/order/matched.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/order/order.hpp"

#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "graphs.hpp"
#include "held.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <ranges>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::TimingTree;
using biyos::linalg::Amd;
using biyos::linalg::Matched;
using biyos::linalg::Natural;
using biyos::linalg::Ordering;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::test::arrow;
using biyos::test::brick_name;
using biyos::test::Contract;
using biyos::test::filled;
using biyos::test::grid;
using biyos::test::held;
using biyos::test::kSizes;
using biyos::test::linalg_env;
using biyos::test::quasidefinite;
using biyos::test::refusal;
using biyos::test::registered;
using biyos::test::scattered;
using biyos::test::Sizes;

Permutation ordered(Ordering &ordering, const Pattern &graph, const Ordering::Hints &hints = {})
{
    Env env;
    TimingTree tree;
    ordering.prepare(graph.size(), graph.entries());
    return ordering.order(graph, hints, {env.stream(), tree});
}

std::string refused(std::vector<Index> pairs)
{
    Natural natural;
    return refusal([&] { ordered(natural, arrow(4), {.pairs = pairs}); });
}

std::vector<Index> identity(Index n)
{
    std::vector<Index> order(static_cast<std::size_t>(n));
    std::iota(order.begin(), order.end(), Index{0});
    return order;
}

std::vector<Pattern> graphs()
{
    return {Pattern(0, {0}, {}), arrow(1), arrow(7), grid(5), scattered(3, 40, 90)};
}

bool together(const Permutation &permutation, std::span<const Index> pairs)
{
    const std::span<const Index> places = permutation.inverse();
    for (std::size_t i = 0; i < pairs.size(); ++i)
    {
        const Index partner = pairs[i];
        if (partner != -1 && std::abs(places[i] - places[static_cast<std::size_t>(partner)]) != 1)
        {
            return false;
        }
    }
    return true;
}

bool permutes(const Permutation &permutation)
{
    std::vector<Index> sorted = held(permutation.order());
    std::ranges::sort(sorted);
    return sorted == identity(permutation.size());
}

class OrderingTest : public Contract<Ordering, linalg_env>
{
};

Offset natural_fill(const Pattern &graph)
{
    return filled(graph, Permutation(identity(graph.size())));
}

Offset amd_fill(const Pattern &graph)
{
    Amd amd;
    return filled(graph, ordered(amd, graph));
}

}

TEST(OrderTest, Natural)
{
    Natural natural;
    EXPECT_EQ(held(ordered(natural, grid(3)).order()), identity(9));
    EXPECT_EQ(held(ordered(natural, arrow(1)).order()), identity(1));
    EXPECT_FALSE(natural.capabilities().adjacent);
    EXPECT_FALSE(natural.capabilities().locked);
}

TEST(OrderTest, Empty)
{
    Natural natural;
    EXPECT_EQ(ordered(natural, Pattern(0, {0}, {})).size(), 0);
}

TEST(OrderTest, Pairs)
{
    Natural natural;
    const std::vector<Index> pairs{2, -1, 0, -1};
    EXPECT_EQ(held(ordered(natural, arrow(4), {.pairs = pairs}).order()), identity(4));
}

TEST(OrderTest, PairCount)
{
    EXPECT_EQ(refused({-1, -1, -1}), "invalid argument: pairs: 3 partners for size 4");
}

TEST(OrderTest, PairRange)
{
    EXPECT_EQ(refused({-1, 4, -1, -1}), "invalid argument: pair of 1: partner 4 out of range");
    EXPECT_EQ(refused({-1, -1, -2, -1}), "invalid argument: pair of 2: partner -2 out of range");
    EXPECT_EQ(refused({-1, -1, -1, 4}), "invalid argument: pair of 3: partner 4 out of range");
}

TEST(OrderTest, PairSelf)
{
    EXPECT_EQ(refused({-1, -1, 2, -1}), "invalid argument: pair of 2: is itself");
}

TEST(OrderTest, PairElsewhere)
{
    EXPECT_EQ(refused({1, 2, 1, -1}), "invalid argument: pair of 0: partner 1 is paired elsewhere");
    EXPECT_EQ(refused({3, -1, -1, -1}),
              "invalid argument: pair of 0: partner 3 is paired elsewhere");
}

TEST(OrderTest, Signs)
{
    Natural natural;
    const std::vector<std::int8_t> zero{1, 0, -1, 1};
    const std::vector<std::int8_t> short_signs{1, -1};
    const Pattern graph = arrow(4);
    EXPECT_EQ(refusal([&] { ordered(natural, graph, {.signs = zero}); }),
              "invalid argument: sign of 1: is 0, not 1 or -1");
    EXPECT_EQ(refusal([&] { ordered(natural, graph, {.signs = short_signs}); }),
              "invalid argument: signs: 2 for size 4");
}

TEST(OrderTest, Timed)
{
    Env env;
    TimingTree tree;
    Natural natural;
    natural.prepare(4, 7);
    natural.order(arrow(4), {}, {env.stream(), tree});
    const auto named = [](const TimingTree::Node &node) { return node.name == "order"; };
    EXPECT_EQ(std::ranges::count_if(tree.nodes(), named), 1);
}

TEST(OrderTest, Filled)
{
    const Permutation reversed({5, 4, 3, 2, 1, 0});
    EXPECT_EQ(filled(arrow(6), Permutation(identity(6))), Offset{21});
    EXPECT_EQ(filled(arrow(6), reversed), Offset{11});
    EXPECT_EQ(filled(grid(2), Permutation(identity(4))), Offset{9});
    EXPECT_EQ(filled(grid(3), Permutation(identity(9))), Offset{29});
}

TEST(OrderTest, Amd)
{
    Amd amd;
    EXPECT_EQ(ordered(amd, grid(4)).size(), 16);
    EXPECT_FALSE(amd.capabilities().adjacent);
    EXPECT_FALSE(amd.capabilities().locked);
}

TEST(OrderTest, AmdArrow)
{
    for (const Index n : {5, 20, 200})
    {
        EXPECT_EQ(amd_fill(arrow(n)), Offset{2 * n - 1});
        EXPECT_EQ(natural_fill(arrow(n)), Offset{n} * (n + 1) / 2);
    }
}

TEST(OrderTest, AmdGrid)
{
    for (const Index side : {4, 8, 16, 24})
    {
        EXPECT_LT(amd_fill(grid(side)), natural_fill(grid(side)));
    }
}

TEST(OrderTest, AmdScattered)
{
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
        const Pattern graph = scattered(seed, 60, 120);
        EXPECT_LT(amd_fill(graph), natural_fill(graph));
    }
}

TEST(OrderTest, AmdSystems)
{
    for (std::uint64_t seed = 1; seed <= 10; ++seed)
    {
        const Pattern graph = quasidefinite(seed, kSizes).matrix.pattern();
        EXPECT_LT(amd_fill(graph), natural_fill(graph));
    }
}

TEST(OrderTest, AmdFill)
{
    EXPECT_EQ(amd_fill(grid(8)), Offset{361});
    EXPECT_EQ(amd_fill(grid(16)), Offset{2123});
    EXPECT_EQ(amd_fill(grid(24)), Offset{5835});
    EXPECT_EQ(amd_fill(grid(32)), Offset{11961});
    EXPECT_EQ(amd_fill(scattered(1, 200, 600)), Offset{3725});
    EXPECT_EQ(amd_fill(scattered(2, 200, 600)), Offset{3772});
    EXPECT_EQ(amd_fill(scattered(3, 200, 600)), Offset{3864});
    const Sizes sizes{.primal = 60, .dual = 30, .links = 3};
    EXPECT_EQ(amd_fill(quasidefinite(1, sizes).matrix.pattern()), Offset{1423});
    EXPECT_EQ(amd_fill(quasidefinite(2, sizes).matrix.pattern()), Offset{1530});
    EXPECT_EQ(amd_fill(quasidefinite(3, sizes).matrix.pattern()), Offset{1410});
}

TEST_P(OrderingTest, Permutes)
{
    const auto brick = made();
    for (const Pattern &graph : graphs())
    {
        const Permutation permutation = ordered(*brick, graph);
        EXPECT_EQ(permutation.size(), graph.size());
        EXPECT_TRUE(permutes(permutation));
    }
}

TEST_P(OrderingTest, Repeats)
{
    const auto brick = made();
    const auto other = made();
    for (const Pattern &graph : graphs())
    {
        const std::vector<Index> first = held(ordered(*brick, graph).order());
        EXPECT_EQ(held(ordered(*brick, graph).order()), first);
        EXPECT_EQ(held(ordered(*other, graph).order()), first);
    }
}

TEST_P(OrderingTest, Pairs)
{
    const auto brick = made();
    const std::vector<Index> pairs{1, 0, -1, -1, 7, 8, -1, 4, 5};
    const Permutation paired = ordered(*brick, grid(3), {.pairs = pairs});
    if (brick->capabilities().adjacent)
    {
        EXPECT_TRUE(together(paired, pairs));
    }
    else
    {
        EXPECT_EQ(held(paired.order()), held(ordered(*brick, grid(3)).order()));
    }
}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         OrderingTest,
                         testing::ValuesIn(registered<Ordering, linalg_env>()),
                         brick_name);

TEST(OrderTest, Listed)
{
    EXPECT_EQ((registered<Ordering, linalg_env>()),
              (std::vector<std::string>{"natural", "amd", "matched"}));
}

TEST(OrderTest, Selected)
{
    const auto env = linalg_env();
    const auto brick = env->registry().select<Ordering>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Amd *>(brick.get()), nullptr);
}

TEST(OrderTest, SelectedNatural)
{
    const auto env = linalg_env();
    env->options().set_string(Option::LinalgOrder, "natural");
    const auto brick = env->registry().select<Ordering>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Natural *>(brick.get()), nullptr);
}

TEST(OrderTest, SelectedMatched)
{
    const auto env = linalg_env();
    env->options().set_string(Option::LinalgOrder, "matched");
    const auto brick = env->registry().select<Ordering>(Lookup(env->options()));
    EXPECT_NE(dynamic_cast<Matched *>(brick.get()), nullptr);
}
