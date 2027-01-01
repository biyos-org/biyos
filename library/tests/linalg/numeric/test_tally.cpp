#include "linalg/numeric/tally.hpp"

#include "linalg/factor/factor.hpp"
#include "linalg/pivot/pivot.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::linalg::Counts;
using biyos::linalg::Elimination;
using biyos::linalg::Report;
using biyos::linalg::numeric::Tally;

TEST(TallyTest, Late)
{
    const std::vector<Index> permutation{3, 0, 2, 1, 4};
    const Elimination elimination{.count = 3,
                                  .permutation = permutation,
                                  .d = {},
                                  .counts = {},
                                  .claim = Report::Claim::Exact};
    Tally tally;
    tally.add(elimination, 2);
    EXPECT_EQ(tally.delayed, 2);
    tally.add(elimination, 3);
    EXPECT_EQ(tally.delayed, 3);
    tally.add(elimination, 4);
    EXPECT_EQ(tally.delayed, 3);
}

TEST(TallyTest, Merge)
{
    Tally tally{.counts = {.positive = 1,
                           .negative = 2,
                           .zero = 3,
                           .pairs = 4,
                           .perturbed = 5,
                           .nonfinite = 6,
                           .weak = 7},
                .delayed = 7,
                .claim = Report::Claim::Perturbed};
    const Tally other{.counts = {.positive = 10,
                                 .negative = 20,
                                 .zero = 30,
                                 .pairs = 40,
                                 .perturbed = 50,
                                 .nonfinite = 60,
                                 .weak = 70},
                      .delayed = 70,
                      .claim = Report::Claim::Exact};
    tally.merge(other);
    const Counts counts = tally.counts;
    EXPECT_EQ(counts.positive, 11);
    EXPECT_EQ(counts.negative, 22);
    EXPECT_EQ(counts.zero, 33);
    EXPECT_EQ(counts.pairs, 44);
    EXPECT_EQ(counts.perturbed, 55);
    EXPECT_EQ(counts.nonfinite, 66);
    EXPECT_EQ(counts.weak, 77);
    EXPECT_EQ(tally.delayed, 77);
    EXPECT_EQ(tally.claim, Report::Claim::Perturbed);
    tally.merge(Tally{.counts = {}, .delayed = 0, .claim = Report::Claim::None});
    EXPECT_EQ(tally.claim, Report::Claim::None);
}

}
