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
#include "linalg/numeric/pass.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "star.hpp"
#include "symbolic/cases.hpp"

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
using biyos::linalg::Pairing;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Shelves;
using biyos::linalg::Threads;
using biyos::linalg::Threshold;
using biyos::linalg::numeric::Entries;
using biyos::linalg::numeric::Quota;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::Costs;
using biyos::linalg::symbolic::Load;
using biyos::linalg::symbolic::parents_of;
using biyos::linalg::symbolic::Tree;
using biyos::test::kSettings;
using biyos::test::Star;
using biyos::test::stored_bits;

constexpr std::size_t kCounts[] = {1, 2, 4, 8};
constexpr std::size_t kPool = 8;
constexpr Offset kGrains[] = {kLargestOffset, 60, 1};
constexpr Costs kSolving{.front = 0, .block = 0, .addition = 0, .fill = 0, .solve = 1};
constexpr Offset kSides = 7;
constexpr Real kStrong = 1.0;
constexpr Real kFaint = 1e-5;

Matrix starred(Real pivot)
{
    const Star star{.leaves = 24, .border = 2, .pivot = pivot, .corner = 1.0};
    std::vector<Star> shapes(12, star);
    shapes.push_back({.leaves = 200, .border = 2, .pivot = pivot, .corner = 1.0});
    return biyos::test::stars(shapes);
}

struct Seen
{
    bool spent;
    Load growth;
    Report::Claim claim;
    std::vector<std::uint64_t> bits;
};

class QuotaTest : public testing::TestWithParam<std::size_t>
{
  protected:
    QuotaTest()
        : pattern_(starred(kStrong).pattern()), tree_(analyse(pattern_,
                                                              biyos::test::amd_of(pattern_),
                                                              {.costs = kSolving, .slack = 0.0},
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

INSTANTIATE_TEST_SUITE_P(Threads, QuotaTest, testing::ValuesIn(kCounts));
