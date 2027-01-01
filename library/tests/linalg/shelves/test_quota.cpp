#include "linalg/shelves/shelves.hpp"

#include "chain.hpp"
#include "core/env/env.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/timer.hpp"
#include "factors.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "star.hpp"
#include "symbolic/cases.hpp"
#include "twig.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kLargestOffset;
using biyos::Offset;
using biyos::Pool;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::column_largest;
using biyos::linalg::Job;
using biyos::linalg::Matrix;
using biyos::linalg::Native;
using biyos::linalg::Pairing;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Entries;
using biyos::linalg::numeric::Panel;
using biyos::linalg::numeric::Quota;
using biyos::linalg::numeric::Store;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Grown;
using biyos::linalg::symbolic::Load;
using biyos::linalg::symbolic::load_of;
using biyos::linalg::symbolic::parents_of;
using biyos::linalg::symbolic::Tree;
using biyos::test::Chain;
using biyos::test::chained;
using biyos::test::Grove;
using biyos::test::groves;
using biyos::test::kSettings;
using biyos::test::Star;
using biyos::test::stored_bits;
using biyos::test::Twig;

constexpr std::size_t kCounts[] = {1, 2, 4, 8};
constexpr std::size_t kPool = 8;
constexpr Offset kGrains[] = {kLargestOffset, 60, 1};
constexpr Costs kSolving{.front = 0, .block = 0, .addition = 0, .fill = 0, .solve = 1};
constexpr Costs kSumming{.front = 0, .block = 0, .addition = 1, .fill = 0, .solve = 0};
constexpr Costs kStacking{.front = 0, .block = 0, .addition = 30, .fill = 0, .solve = 0};
constexpr Offset kSides = 7;
constexpr Real kStrong = 1.0;
constexpr Real kFaint = 1e-5;
constexpr Chain kChain{.stages = 10, .width = 12, .pivot = 1e-7};
constexpr Chain kPairs{.stages = 10, .width = 1, .pivot = 1e-7};
constexpr Twig kPassing{.columns = 2, .weak = 2, .below = 60, .pivot = 1e-5};
constexpr Twig kSplit{.columns = 2, .weak = 1, .below = 60, .pivot = 1e-5};
constexpr Twig kWhole{.columns = 2, .weak = 0, .below = 60, .pivot = 1e-5};
constexpr Twig kFirst[] = {kPassing, kPassing, kPassing, kPassing};
constexpr Twig kSecond[] = {kWhole, kSplit, kSplit, kSplit, kSplit};
constexpr Grove kGroves[] = {{.twigs = kFirst, .root = 180}, {.twigs = kSecond, .root = 180}};
constexpr Offset kStops = 20;

Matrix starred(Real pivot)
{
    const Star star{.leaves = 24, .border = 2, .pivot = pivot, .corner = 1.0};
    std::vector<Star> shapes(12, star);
    shapes.push_back({.leaves = 200, .border = 2, .pivot = pivot, .corner = 1.0});
    return biyos::test::stars(shapes);
}

Load done_of(const Store &store, const Tree &tree)
{
    Load done;
    for (std::size_t node = 0; node < tree.nodes.size(); ++node)
    {
        const Panel &panel = store.panel(to_index(node));
        const Grown grown{.columns = panel.count, .front = panel.front, .closed = true};
        done.add(load_of(tree.nodes[node], grown, tree.costs));
    }
    return done;
}

struct Seen
{
    bool spent;
    Load growth;
    Load done;
    Report::Claim claim;
    std::vector<std::uint64_t> bits;
};

class QuotaTest : public testing::TestWithParam<std::size_t>
{
  protected:
    QuotaTest() : QuotaTest(starred(kStrong), kSolving) {}

    QuotaTest(const Matrix &a, const Costs &costs)
        : pattern_(a.pattern()), tree_(analyse(pattern_,
                                               biyos::test::amd_of(pattern_),
                                               {.costs = costs, .slack = 0.0},
                                               {env_.stream(), timings_})),
          children_(parents_of(tree_.nodes)), entries_(pattern_, tree_),
          scale_(to_size(pattern_.size()), 1.0), references_(scale_.size(), 0.0)
    {
    }

    std::unique_ptr<Shelves> analysed(Offset grain)
    {
        auto shelves =
            std::make_unique<Shelves>(Threads{.pool = pool_, .count = GetParam(), .grain = grain});
        shelves->analyse(tree_, Threshold());
        return shelves;
    }

    Seen seen(Shelves &shelves, const Matrix &a, const Quota &quota)
    {
        column_largest(pattern_, a.values(), scale_, Pairing::Paired, references_);
        const Job job{.tree = tree_,
                      .children = children_,
                      .entries = entries_,
                      .input = {.values = a.values(),
                                .scale = scale_,
                                .signs = {},
                                .references = references_,
                                .settings = kSettings},
                      .kernel = kernel_,
                      .deadline = nullptr,
                      .quota = quota};
        while (!shelves.run(job))
        {
            shelves.grow();
        }
        Seen seen{.spent = shelves.spent(),
                  .growth = shelves.growth(),
                  .done = {},
                  .claim = shelves.tally().claim,
                  .bits = {}};
        if (seen.claim != Report::Claim::None)
        {
            seen.done = done_of(shelves.store(), tree_);
            seen.bits = stored_bits(shelves.store());
        }
        return seen;
    }

    void expect_done(const Matrix &a)
    {
        for (const Offset grain : kGrains)
        {
            const auto shelves = analysed(grain);
            const Seen whole = seen(*shelves, a, {});
            Load charged = load_of(tree_.nodes, tree_.costs);
            charged.add(whole.growth);
            EXPECT_EQ(charged.factor, whole.done.factor);
            EXPECT_EQ(charged.side, whole.done.side);
        }
    }

    void expect_bounded(const Matrix &a)
    {
        for (const Offset grain : kGrains)
        {
            const auto shelves = analysed(grain);
            const Offset growth = seen(*shelves, a, {}).growth.total(kSides);
            EXPECT_GE(growth, kStops);
            for (Offset stop = 0; stop < kStops; ++stop)
            {
                const Offset quota = stop * growth / kStops;
                const Seen stopped = seen(*shelves, a, {.growth = quota, .sides = kSides});
                EXPECT_TRUE(stopped.spent);
                EXPECT_GT(stopped.growth.total(kSides), quota);
                EXPECT_LE(stopped.growth.total(kSides), growth);
            }
        }
    }

    Env env_;
    Pool pool_{kPool};
    TimingTree timings_;
    Native kernel_;
    Pattern pattern_;
    Tree tree_;
    Children children_;
    Entries entries_;
    std::vector<Real> scale_;
    std::vector<Real> references_;
};

class ChainQuotaTest : public QuotaTest
{
  protected:
    ChainQuotaTest() : QuotaTest(chained(kChain), kSolving) {}
};

class PairQuotaTest : public QuotaTest
{
  protected:
    PairQuotaTest() : QuotaTest(chained(kPairs), kSumming) {}
};

class TwigQuotaTest : public QuotaTest
{
  protected:
    TwigQuotaTest() : QuotaTest(groves(kGroves), kStacking) {}
};

}

TEST_P(QuotaTest, Planned)
{
    for (const Offset grain : kGrains)
    {
        const auto shelves = analysed(grain);
        const Seen run = seen(*shelves, starred(kStrong), {.growth = 0, .sides = kSides});
        EXPECT_FALSE(run.spent);
        EXPECT_EQ(run.claim, Report::Claim::Exact);
        EXPECT_EQ(run.growth.total(kSides), 0);
    }
}

TEST_P(QuotaTest, Spent)
{
    for (const Offset grain : kGrains)
    {
        const auto shelves = analysed(grain);
        const Seen whole = seen(*shelves, starred(kFaint), {});
        EXPECT_FALSE(whole.spent);
        EXPECT_GT(whole.growth.factor, 0);
        EXPECT_GT(whole.growth.side, 0);
        for (const Offset sides : {Offset{0}, kSides})
        {
            const Offset growth = whole.growth.total(sides);
            const Seen stopped =
                seen(*shelves, starred(kFaint), {.growth = growth - 1, .sides = sides});
            EXPECT_TRUE(stopped.spent);
            EXPECT_EQ(stopped.claim, Report::Claim::None);
            EXPECT_GE(stopped.growth.total(sides), growth);
            const Seen again = seen(*shelves, starred(kFaint), {.growth = growth, .sides = sides});
            EXPECT_FALSE(again.spent);
            EXPECT_EQ(again.claim, Report::Claim::Exact);
            EXPECT_EQ(again.growth.total(sides), growth);
            EXPECT_EQ(again.bits, whole.bits);
        }
    }
}

TEST_P(QuotaTest, Done)
{
    expect_done(starred(kFaint));
}

TEST_P(ChainQuotaTest, Done)
{
    expect_done(chained(kChain));
}

TEST_P(ChainQuotaTest, Bounded)
{
    expect_bounded(chained(kChain));
}

TEST_P(PairQuotaTest, Done)
{
    expect_done(chained(kPairs));
}

TEST_P(TwigQuotaTest, Done)
{
    expect_done(groves(kGroves));
}

TEST_P(TwigQuotaTest, Bounded)
{
    expect_bounded(groves(kGroves));
}

INSTANTIATE_TEST_SUITE_P(Threads, ChainQuotaTest, testing::ValuesIn(kCounts));
INSTANTIATE_TEST_SUITE_P(Threads, PairQuotaTest, testing::ValuesIn(kCounts));
INSTANTIATE_TEST_SUITE_P(Threads, QuotaTest, testing::ValuesIn(kCounts));
INSTANTIATE_TEST_SUITE_P(Threads, TwigQuotaTest, testing::ValuesIn(kCounts));
