#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "elimination/elimination.hpp"
#include "entries.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/quasidefinite.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::Real;
using biyos::to_index;
using biyos::linalg::Block;
using biyos::linalg::Counts;
using biyos::linalg::Elimination;
using biyos::linalg::Quasidefinite;
using biyos::linalg::Report;
using biyos::linalg::Threshold;
using biyos::test::failure;
using biyos::test::front_of;
using biyos::test::Harness;
using biyos::test::Inertia;
using biyos::test::inertia_after;
using biyos::test::kSettings;
using biyos::test::kWide;
using biyos::test::permuted;
using biyos::test::quasidefinite;
using biyos::test::quasidefinite_systems;
using biyos::test::rebuilt;
using biyos::test::SignList;
using biyos::test::signs_of;
using biyos::test::System;

constexpr std::uint64_t kSeed = 5;
constexpr Index kLong = 70;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

template <typename Pivot> class PivotingTest : public Harness<Pivot>
{
  protected:
    bool unprepared(Block &front, const SignList &signs)
    {
        const std::string message =
            failure([&] { this->run(front, front.rows(), signs, kSettings); }, ErrorKind::Internal);
        return message.ends_with("pivoting: was not prepared for the front");
    }
};

using Bricks = testing::Types<Threshold, Quasidefinite>;
TYPED_TEST_SUITE(PivotingTest, Bricks);

}

TYPED_TEST(PivotingTest, Inertia)
{
    for (const System &system : quasidefinite_systems())
    {
        const Index n = system.dense.rows();
        for (const Index summed : {n, n / 2, Index{0}})
        {
            Block front = system.dense;
            const Elimination elimination =
                this->eliminated(front, summed, signs_of(front, summed), kSettings);
            const Counts &counts = elimination.counts;
            EXPECT_EQ(counts.positive + counts.negative + counts.zero, elimination.count);
            EXPECT_EQ(counts.perturbed, 0);
            EXPECT_EQ(counts.nonfinite, 0);
            EXPECT_EQ(elimination.claim, Report::Claim::Exact);
            const Inertia inertia = inertia_after(front, elimination);
            EXPECT_EQ(inertia.positive, system.inertia.positive);
            EXPECT_EQ(inertia.negative, system.inertia.negative);
            EXPECT_EQ(inertia.zero, system.inertia.zero);
        }
    }
}

TYPED_TEST(PivotingTest, Rebuilt)
{
    for (const System &system : quasidefinite_systems())
    {
        const Index n = system.dense.rows();
        for (const Index summed : {n, n - 3, Index{1}})
        {
            Block front = system.dense;
            const Elimination elimination =
                this->eliminated(front, summed, signs_of(front, summed), kSettings);
            EXPECT_EQ(to_index(elimination.permutation.size()), summed);
            EXPECT_EQ(to_index(elimination.d.main.size()), elimination.count);
            this->expect_rebuilt(rebuilt(front, elimination),
                                 permuted(system.dense, elimination.permutation));
        }
    }
}

TYPED_TEST(PivotingTest, Narrow)
{
    const System system = quasidefinite(kSeed, kWide);
    for (const Index summed : {system.dense.rows(), kLong, Index{1}, Index{0}})
    {
        const SignList signs = signs_of(system.dense, summed);
        EXPECT_EQ(this->expect_narrow(system.dense, summed, signs, kSettings), 0);
    }
}

TYPED_TEST(PivotingTest, Nonfinite)
{
    Block front = front_of(2, {{0, 0, kNan}, {1, 1, 1.0}});
    const Elimination elimination = this->eliminated(front, 2, {1, 1}, kSettings);
    EXPECT_EQ(elimination.counts.nonfinite, 1);
    EXPECT_EQ(elimination.claim, Report::Claim::None);
}

TYPED_TEST(PivotingTest, Unprepared)
{
    Block front = front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 1.0}});
    EXPECT_TRUE(this->unprepared(front, {1, 1, 1}));
    this->brick_.prepare(2);
    EXPECT_TRUE(this->unprepared(front, {1, 1, 1}));
}
