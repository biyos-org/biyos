#include "linalg/matching/compressed.hpp"
#include "linalg/matching/pairing.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/order/matched.hpp"
#include "linalg/order/order.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "graphs.hpp"
#include "held.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/partner.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Amd;
using biyos::linalg::compressed;
using biyos::linalg::kAlone;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matched;
using biyos::linalg::matching_of;
using biyos::linalg::Matrix;
using biyos::linalg::nodes_of;
using biyos::linalg::Ordering;
using biyos::linalg::pairs_of;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::test::assemble;
using biyos::test::Entry;
using biyos::test::grid;
using biyos::test::held;
using biyos::test::linalg_env;
using biyos::test::Link;
using biyos::test::linked;
using biyos::test::refusal;

constexpr Index kSide = 20;
constexpr Index kStride = 7;
constexpr Index kWidth = 3;
constexpr Real kDiagonal = 5.0;

struct Kkt
{
    Matrix matrix;
    std::vector<std::int8_t> signs;
    Index rows;
};

std::vector<Index> ordered(Ordering &ordering, const Pattern &graph, const Ordering::Hints &hints)
{
    Env env;
    TimingTree tree;
    ordering.prepare(graph.size(), graph.entries());
    return held(ordering.order(graph, hints, {env.stream(), tree}).order());
}

std::vector<Index> positions(std::span<const Index> order)
{
    std::vector<Index> places(order.size());
    for (std::size_t k = 0; k < order.size(); ++k)
    {
        places[to_size(order[k])] = to_index(k);
    }
    return places;
}

void add_hessian(std::vector<Entry> &entries)
{
    const Pattern lattice = grid(kSide);
    for (Index j = 0; j < lattice.size(); ++j)
    {
        for (const Index i : lattice.column(j))
        {
            entries.push_back({.row = i, .column = j, .value = i == j ? kDiagonal : -1.0});
        }
    }
}

void add_rows(std::vector<Entry> &entries, Index n)
{
    Index row = n;
    for (Index v = 0; v + 1 < n; v += 2)
    {
        for (Index k = 0; k < kWidth; ++k)
        {
            const Real value = 1.0 + static_cast<Real>(k);
            entries.push_back({.row = row, .column = (v + k * kStride) % n, .value = value});
        }
        entries.push_back({.row = row, .column = row, .value = 0.0});
        ++row;
    }
}

Kkt saddle()
{
    const Index n = kSide * kSide;
    std::vector<Entry> entries;
    add_hessian(entries);
    add_rows(entries, n);
    const Index size = n + n / 2;
    std::vector<std::int8_t> signs(to_size(size), 1);
    std::fill(signs.begin() + n, signs.end(), std::int8_t{-1});
    return {.matrix = assemble(size, std::move(entries)), .signs = std::move(signs), .rows = n / 2};
}

std::unique_ptr<LinearSolver> multifrontal(Env &env, const std::string &order)
{
    env.options().set_string(Option::LinalgOrder, order);
    return env.registry().make<LinearSolver>("multifrontal", Lookup(env.options()));
}

Report factored(const std::string &order, const Kkt &kkt)
{
    const auto env = linalg_env();
    TimingTree tree;
    const auto solver = multifrontal(*env, order);
    solver->analyse(kkt.matrix.pattern(), {.signs = kkt.signs}, {env->stream(), tree});
    return solver->factor(kkt.matrix.values(), {env->stream(), tree});
}

Pattern star()
{
    const std::vector<Link> links{{.row = 3, .column = 0},
                                  {.row = 3, .column = 1},
                                  {.row = 2, .column = 0}};
    return linked(4, links);
}

}

TEST(MatchedTest, Capabilities)
{
    const Matched matched;
    EXPECT_TRUE(matched.capabilities().adjacent);
    EXPECT_FALSE(matched.capabilities().locked);
}

TEST(MatchedTest, Unhinted)
{
    for (const Pattern &graph : {grid(6), star(), biyos::test::scattered(4, 80, 200)})
    {
        Matched matched;
        Amd amd;
        EXPECT_EQ(ordered(matched, graph, {}), ordered(amd, graph, {}));
    }
}

TEST(MatchedTest, LeastDegree)
{
    const std::vector<std::int8_t> signs{1, 1, 1, -1};
    EXPECT_EQ(matching_of(star(), signs), (std::vector<Index>{kAlone, 3, kAlone, 1}));
}

TEST(MatchedTest, LowestTie)
{
    const std::vector<Link> links{{.row = 2, .column = 0}, {.row = 2, .column = 1}};
    const std::vector<std::int8_t> signs{1, 1, -1};
    EXPECT_EQ(matching_of(linked(3, links), signs), (std::vector<Index>{2, kAlone, 0}));
}

TEST(MatchedTest, Alone)
{
    const std::vector<Link> links{{.row = 1, .column = 0},
                                  {.row = 2, .column = 0},
                                  {.row = 3, .column = 2}};
    const std::vector<std::int8_t> signs{1, -1, -1, -1};
    EXPECT_EQ(matching_of(linked(4, links), signs), (std::vector<Index>{1, 0, kAlone, kAlone}));
}

TEST(MatchedTest, Unsigned)
{
    EXPECT_EQ(matching_of(star(), {}), (std::vector<Index>(4, kAlone)));
}

TEST(MatchedTest, Given)
{
    const std::vector<std::int8_t> signs{1, 1, 1, -1};
    const std::vector<Index> pairs{3, kAlone, kAlone, 0};
    EXPECT_EQ(pairs_of(star(), {.signs = signs, .pairs = pairs}), pairs);
    Matched matched;
    const std::vector<Index> places =
        positions(ordered(matched, star(), {.signs = signs, .pairs = pairs}));
    EXPECT_EQ(places[3], places[0] + 1);
}

TEST(MatchedTest, Lead)
{
    const std::vector<Index> pairs{2, kAlone, 0};
    const std::vector<std::int8_t> rising{-1, 1, 1};
    EXPECT_EQ(nodes_of(pairs, rising).lead, (std::vector<Index>{2, 1}));
    EXPECT_EQ(nodes_of(pairs, rising).follow, (std::vector<Index>{0, kAlone}));
    EXPECT_EQ(nodes_of(pairs, {}).lead, (std::vector<Index>{0, 1}));
    EXPECT_EQ(nodes_of(pairs, {}).follow, (std::vector<Index>{2, kAlone}));
    EXPECT_EQ(nodes_of(pairs, {}).of, (std::vector<Index>{0, 1, 0}));
}

TEST(MatchedTest, VariableFirst)
{
    const std::vector<Link> links{{.row = 1, .column = 0}};
    const std::vector<std::int8_t> signs{-1, 1};
    Matched matched;
    EXPECT_EQ(ordered(matched, linked(2, links), {.signs = signs}), (std::vector<Index>{1, 0}));
}

TEST(MatchedTest, Compressed)
{
    const std::vector<Index> pairs{kAlone, 3, kAlone, 1};
    const Pattern reduced = compressed(star(), nodes_of(pairs, {}));
    EXPECT_EQ(reduced.size(), 3);
    EXPECT_EQ(held(reduced.starts()), (std::vector<biyos::Offset>{0, 3, 4, 5}));
    EXPECT_EQ(held(reduced.rows()), (std::vector<Index>{0, 1, 2, 1, 2}));
}

TEST(MatchedTest, Adjacent)
{
    const Kkt kkt = saddle();
    Matched matched;
    const std::vector<Index> order = ordered(matched, kkt.matrix.pattern(), {.signs = kkt.signs});
    const std::vector<Index> places = positions(order);
    const Index n = kkt.matrix.pattern().size();
    for (Index row = n - kkt.rows; row < n; ++row)
    {
        const Index before = order[to_size(places[to_size(row)] - 1)];
        EXPECT_EQ(kkt.signs[to_size(before)], 1);
        EXPECT_TRUE(std::ranges::binary_search(kkt.matrix.pattern().column(before), row));
    }
}

TEST(MatchedTest, Stranger)
{
    Matched matched;
    const std::vector<Index> pairs{kAlone, 2, 1, kAlone};
    EXPECT_EQ(refusal([&] { ordered(matched, biyos::test::arrow(4), {.pairs = pairs}); }),
              "invalid argument: pair of 1: partner 2 is not a neighbour");
}

TEST(MatchedTest, Analysed)
{
    const auto env = linalg_env();
    TimingTree tree;
    const auto solver = multifrontal(*env, "matched");
    const Pattern graph = biyos::test::arrow(4);
    const std::vector<Index> pairs{kAlone, 2, 1, kAlone};
    EXPECT_EQ(refusal([&] { solver->analyse(graph, {.pairs = pairs}, {env->stream(), tree}); }),
              "invalid argument: pair of 1: partner 2 is not a neighbour");
}

TEST(MatchedTest, Delays)
{
    const Kkt kkt = saddle();
    const Report amd = factored("amd", kkt);
    const Report matched = factored("matched", kkt);
    EXPECT_EQ(matched.inertia.negative, kkt.rows);
    EXPECT_EQ(amd.inertia.negative, kkt.rows);
    EXPECT_EQ(matched.delayed, 0);
    EXPECT_GT(amd.delayed, kkt.rows / 20);
}
