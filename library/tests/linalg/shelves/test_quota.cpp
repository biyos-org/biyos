#include "linalg/shelves/shelves.hpp"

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
#include "linalg/pivot/threshold.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"
#include "star.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kLargestOffset;
using biyos::Offset;
using biyos::Pool;
using biyos::Real;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::column_largest;
using biyos::linalg::Job;
using biyos::linalg::Matrix;
using biyos::linalg::Native;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Entries;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::parents_of;
using biyos::linalg::symbolic::Tree;
using biyos::test::kSettings;
using biyos::test::kUnmerged;
using biyos::test::Star;
using biyos::test::stored_bits;

constexpr std::size_t kCounts[] = {1, 2, 4, 8};
constexpr std::size_t kPool = 8;
constexpr Offset kGrains[] = {kLargestOffset, 1};
constexpr Real kStrong = 1.0;
constexpr Real kFaint = 1e-5;

Matrix starred(Real pivot)
{
    const Star star{.leaves = 24, .border = 2, .pivot = pivot, .corner = 1.0};
    return biyos::test::stars(std::vector<Star>(12, star));
}

struct Seen
{
    bool spent;
    Offset opened;
    Report::Claim claim;
    std::vector<std::uint64_t> bits;
};

class QuotaTest : public testing::TestWithParam<std::size_t>
{
  protected:
    QuotaTest()
        : pattern_(starred(kStrong).pattern()), tree_(analyse(pattern_,
                                                              biyos::test::amd_of(pattern_),
                                                              {.costs = kUnmerged, .slack = 0.0},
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

    Seen seen(Shelves &shelves, const Matrix &a, Offset quota)
    {
        column_largest(pattern_, a.values(), scale_, references_);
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
                  .opened = shelves.opened(),
                  .claim = shelves.tally().claim,
                  .bits = {}};
        if (seen.claim != Report::Claim::None)
        {
            seen.bits = stored_bits(shelves.store());
        }
        return seen;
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

}

TEST_P(QuotaTest, Planned)
{
    for (const Offset grain : kGrains)
    {
        const auto shelves = analysed(grain);
        const Seen run = seen(*shelves, starred(kStrong), tree_.statistics.flops);
        EXPECT_FALSE(run.spent);
        EXPECT_EQ(run.claim, Report::Claim::Exact);
        EXPECT_EQ(run.opened, tree_.statistics.flops);
    }
}

TEST_P(QuotaTest, Spent)
{
    for (const Offset grain : kGrains)
    {
        const auto shelves = analysed(grain);
        const Seen whole = seen(*shelves, starred(kFaint), kLargestOffset);
        EXPECT_GT(whole.opened, tree_.statistics.flops);
        EXPECT_FALSE(whole.spent);
        EXPECT_TRUE(seen(*shelves, starred(kFaint), whole.opened - 1).spent);
        const Seen stopped = seen(*shelves, starred(kFaint), tree_.statistics.flops);
        EXPECT_TRUE(stopped.spent);
        EXPECT_GT(stopped.opened, tree_.statistics.flops);
        EXPECT_EQ(stopped.claim, Report::Claim::None);
        const Seen again = seen(*shelves, starred(kFaint), whole.opened);
        EXPECT_FALSE(again.spent);
        EXPECT_EQ(again.claim, Report::Claim::Exact);
        EXPECT_EQ(again.opened, whole.opened);
        EXPECT_EQ(again.bits, whole.bits);
    }
}

TEST_P(QuotaTest, Nothing)
{
    for (const Offset grain : kGrains)
    {
        const auto shelves = analysed(grain);
        EXPECT_TRUE(seen(*shelves, starred(kStrong), 0).spent);
    }
}

INSTANTIATE_TEST_SUITE_P(Threads, QuotaTest, testing::ValuesIn(kCounts));
