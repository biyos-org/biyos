#include "linalg/shelves/shelves.hpp"

#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "entries.hpp"
#include "factors.hpp"
#include "graphs.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/tiled.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"
#include "spy.hpp"
#include "symbolic/blocks.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Pool;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Job;
using biyos::linalg::kWide;
using biyos::linalg::Matrix;
using biyos::linalg::Pairing;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::Report;
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Entries;
using biyos::linalg::numeric::Store;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::parents_of;
using biyos::linalg::symbolic::Source;
using biyos::linalg::symbolic::Tree;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::dense_of;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::expect_rebuilt;
using biyos::test::kCosts;
using biyos::test::kSettings;
using biyos::test::kUnmerged;
using biyos::test::restored;
using biyos::test::Spy;
using biyos::test::stored_bits;
using biyos::test::stored_indices;
using biyos::test::with_blocks;

constexpr std::size_t kCounts[] = {1, 2, 3, 8, 16};
constexpr std::size_t kPool = 16;
constexpr Offset kWhole = (std::numeric_limits<Offset>::max)();
constexpr Offset kGrains[] = {kWhole, 1};
constexpr std::uint64_t kSeed = 3;
constexpr Index kLeaves = 24;
constexpr Index kDelayed = 200;
constexpr Real kWeak = 1e-3;
constexpr Index kReach = 40;
constexpr Index kRoot = kWide + 44;
constexpr Index kScattered = 900;

struct Seen
{
    Index pending = 0;
    Index applying = 0;
    Index both = 0;
    Index regular = 0;
};

struct Lanes
{
    std::size_t count = 1;
    Offset grain = kWhole;
};

struct Factored
{
    Store store;
    Report report;
    Offset peak;
    Index absorptions;
};

Matrix with_holes(const Pattern &pattern, std::uint64_t seed)
{
    Engine engine(seed);
    std::vector<Real> values;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            const bool hole = i == j && biyos::test::below(engine, 2) == 0;
            values.push_back(hole ? 0.0 : dyadic(engine));
        }
    }
    return {pattern, values};
}

Matrix weakened(const Pattern &pattern, Index leaves)
{
    std::vector<Real> values;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        const Real diagonal = j < leaves ? kWeak : Real(pattern.size() + 1);
        for (const Index i : pattern.column(j))
        {
            values.push_back(i == j ? diagonal : 1.0);
        }
    }
    return {pattern, values};
}

Matrix dominant(const Pattern &pattern)
{
    return weakened(pattern, 0);
}

Pattern fringed(Index leaves)
{
    Engine engine(kSeed);
    std::vector<biyos::test::Link> links;
    for (Index leaf = 0; leaf < leaves; ++leaf)
    {
        for (Index k = 0; k < kReach; ++k)
        {
            links.push_back({.row = leaves + biyos::test::below(engine, kRoot), .column = leaf});
        }
    }
    for (Index j = leaves; j < leaves + kRoot; ++j)
    {
        for (Index i = j + 1; i < leaves + kRoot; ++i)
        {
            links.push_back({.row = i, .column = j});
        }
    }
    return biyos::test::linked(leaves + kRoot, links);
}

Index late_in(const Store &store, Index node)
{
    return store.panel(node).summed - store.panel(node).count;
}

class PendingTest : public testing::Test
{
  protected:
    Tree analysed(const Pattern &pattern, const Permutation &order, const Costs &costs)
    {
        return analyse(pattern, order, {.costs = costs, .slack = 0.0}, {env_.stream(), timings_});
    }

    Tree unmerged(const Pattern &pattern)
    {
        return analysed(pattern, biyos::test::natural_of(pattern.size()), kUnmerged);
    }

    Shelves shelved(const Tree &tree, const Lanes &lanes)
    {
        Shelves shelves(Threads{.pool = pool_, .count = lanes.count, .grain = lanes.grain});
        shelves.analyse(tree, Threshold());
        return shelves;
    }

    void factor(Shelves &shelves, Spy &kernel, const Tree &tree, const Matrix &a)
    {
        const Children children(parents_of(tree.nodes));
        const Entries entries(a.pattern(), tree);
        const std::vector<Real> scale(to_size(a.pattern().size()), 1.0);
        std::vector<Real> references(scale.size(), 0.0);
        column_largest(a.pattern(), a.values(), scale, Pairing::Paired, references);
        const Job job{.tree = tree,
                      .children = children,
                      .entries = entries,
                      .input = {.values = a.values(),
                                .scale = scale,
                                .signs = {},
                                .references = references,
                                .settings = kSettings},
                      .kernel = kernel,
                      .deadline = nullptr};
        while (!shelves.run(job))
        {
            shelves.grow();
        }
    }

    Factored factored(const Tree &tree, const Matrix &a, const Lanes &lanes)
    {
        Shelves shelves = shelved(tree, lanes);
        Spy kernel(false);
        factor(shelves, kernel, tree, a);
        Report report;
        fill(report, shelves.tally(), shelves.store());
        return {.store = shelves.store(),
                .report = report,
                .peak = shelves.peak(),
                .absorptions = kernel.absorptions()};
    }

    void expect_same(const Tree &tree, const Matrix &a, const Lanes &lanes, const Factored &want)
    {
        const Factored have = factored(tree, a, lanes);
        EXPECT_EQ(have.report.claim, want.report.claim);
        EXPECT_EQ(have.report.inertia, want.report.inertia);
        EXPECT_EQ(have.report.delayed, want.report.delayed);
        EXPECT_EQ(stored_indices(have.store), stored_indices(want.store));
        EXPECT_EQ(stored_bits(have.store), stored_bits(want.store));
    }

    void expect_lanes(const Tree &tree, const Matrix &a)
    {
        const Factored want = factored(tree, a, {});
        ASSERT_NE(want.report.claim, Report::Claim::None);
        EXPECT_GT(want.report.delayed, 0);
        for (const std::size_t count : kCounts)
        {
            SCOPED_TRACE(count);
            for (const Offset grain : kGrains)
            {
                expect_same(tree, a, {.count = count, .grain = grain}, want);
            }
        }
    }

    void expect_exact(const Tree &tree, const Matrix &a)
    {
        const Factored have = factored(tree, a, {});
        ASSERT_NE(have.report.claim, Report::Claim::None);
        expect_rebuilt(tolerances_, restored(have.store), dense_of(a));
        const Factored whole = factored(with_blocks(tree), a, {});
        if (have.report.inertia.zero == 0 && whole.report.inertia.zero == 0)
        {
            ++seen_.regular;
            EXPECT_EQ(have.report.inertia, whole.report.inertia);
        }
        record(tree, have.store);
    }

    void record(const Tree &tree, const Store &store)
    {
        const auto late = [&](const Source &source) { return late_in(store, source.node) > 0; };
        for (Index node = 0; node < to_index(tree.nodes.size()); ++node)
        {
            const std::span<const Source> sources = tree.sources.of(node);
            const bool pending = tree.nodes[to_size(node)].pending;
            const bool applying = !pending && !sources.empty();
            const bool delayed = late_in(store, node) > 0;
            seen_.pending += pending && delayed ? 1 : 0;
            seen_.applying += applying && delayed ? 1 : 0;
            seen_.both += applying && delayed && std::ranges::any_of(sources, late) ? 1 : 0;
        }
    }

    Env env_;
    Pool pool_{kPool};
    TimingTree timings_;
    Tolerances tolerances_{Lookup(env_.options())};
    Seen seen_;
};

TEST_F(PendingTest, Rebuilt)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name + " " + std::to_string(costs.front));
            const Tree tree = analysed(item.pattern, item.permutation, costs);
            const Matrix a = with_holes(item.pattern, kSeed);
            expect_exact(tree, a);
            expect_same(tree, a, {.grain = 1}, factored(tree, a, {}));
        }
    }
    EXPECT_GT(seen_.pending, 0);
    EXPECT_GT(seen_.applying, 0);
    EXPECT_GT(seen_.both, 0);
    EXPECT_GT(seen_.regular, 0);
}

TEST_F(PendingTest, Peak)
{
    for (const Case &item : cases())
    {
        for (const Costs &costs : kCosts)
        {
            SCOPED_TRACE(item.name + " " + std::to_string(costs.front));
            const Tree tree = analysed(item.pattern, item.permutation, costs);
            const Factored have = factored(tree, dominant(item.pattern), {});
            EXPECT_EQ(have.report.delayed, 0);
            EXPECT_EQ(have.peak, tree.statistics.stack);
            EXPECT_LE(have.peak, with_blocks(tree).statistics.stack);
        }
    }
}

TEST_F(PendingTest, Lanes)
{
    const Pattern pattern = biyos::test::scattered(kSeed, kScattered, 2 * kScattered);
    const Permutation order = biyos::test::amd_of(pattern);
    for (const Costs &costs : kCosts)
    {
        expect_lanes(analysed(pattern, order, costs), with_holes(pattern, kSeed));
    }
}

TEST_F(PendingTest, Widest)
{
    const Pattern pattern = fringed(kLeaves);
    const Tree tree = unmerged(pattern);
    const Matrix a = dominant(pattern);
    factored(tree, a, {.count = kPool});
    EXPECT_EQ(pool_.workers(), 2U);
    factored(tree, a, {.count = 2});
    EXPECT_EQ(pool_.workers(), 1U);
}

TEST_F(PendingTest, Delayed)
{
    const Pattern pattern = fringed(kDelayed);
    const Tree tree = unmerged(pattern);
    const Matrix a = weakened(pattern, kDelayed);
    const Factored want = factored(tree, a, {});
    EXPECT_EQ(want.report.delayed, kDelayed);
    expect_same(tree, a, {.count = kPool}, want);
    EXPECT_EQ(pool_.workers(), 4U);
}

TEST_F(PendingTest, Last)
{
    const Pattern pattern = fringed(kDelayed);
    const Tree tree = unmerged(pattern);
    Shelves shelves = shelved(tree, {.count = kPool});
    Spy kernel(false);
    factor(shelves, kernel, tree, weakened(pattern, kDelayed));
    EXPECT_EQ(pool_.workers(), 4U);
    factor(shelves, kernel, tree, dominant(pattern));
    EXPECT_EQ(pool_.workers(), 4U);
    factor(shelves, kernel, tree, dominant(pattern));
    EXPECT_EQ(pool_.workers(), 2U);
}

TEST_F(PendingTest, Analysed)
{
    const Pattern pattern = fringed(kDelayed);
    const Tree tree = unmerged(pattern);
    Shelves shelves = shelved(tree, {.count = kPool});
    Spy kernel(false);
    factor(shelves, kernel, tree, weakened(pattern, kDelayed));
    shelves.analyse(tree, Threshold());
    factor(shelves, kernel, tree, dominant(pattern));
    EXPECT_EQ(pool_.workers(), 2U);
}

TEST_F(PendingTest, Shared)
{
    const Pattern pattern = fringed(kLeaves);
    const Tree tree = unmerged(pattern);
    const Matrix a = with_holes(pattern, kSeed);
    expect_lanes(tree, a);
    EXPECT_GT(factored(tree, a, {}).absorptions, 1);
}

}
