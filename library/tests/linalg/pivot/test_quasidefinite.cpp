#include "linalg/pivot/quasidefinite.hpp"

#include "core/numbers.hpp"
#include "elimination/elimination.hpp"
#include "entries.hpp"
#include "harness.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/front/window.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::to_index;
using biyos::linalg::Block;
using biyos::linalg::Elimination;
using biyos::linalg::Pivoting;
using biyos::linalg::Quasidefinite;
using biyos::linalg::Report;
using biyos::linalg::Window;
using biyos::test::expect_identity;
using biyos::test::front_of;
using biyos::test::Harness;
using biyos::test::kDelta;
using biyos::test::kPlus;
using biyos::test::kSettings;
using biyos::test::kWide;
using biyos::test::permuted;
using biyos::test::quasidefinite;
using biyos::test::quasidefinite_systems;
using biyos::test::rebuilt;
using biyos::test::refusal;
using biyos::test::SignList;
using biyos::test::signs_of;
using biyos::test::System;

using Settings = Pivoting::Settings;

constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

constexpr Index kPast = Window::kPending + 8;

Index positive_signs(const SignList &signs)
{
    return static_cast<Index>(std::ranges::count(signs, kPlus));
}

class QuasidefiniteTest : public Harness<Quasidefinite>
{
  protected:
    void expect_stopped(Block front, Index summed, const SignList &signs, Index count)
    {
        const Elimination elimination = eliminated(front, summed, signs, kSettings);
        EXPECT_EQ(elimination.count, count);
        EXPECT_EQ(to_index(elimination.permutation.size()), summed);
        EXPECT_EQ(to_index(elimination.d.main.size()), count);
        EXPECT_EQ(to_index(elimination.d.sizes.size()), count);
        EXPECT_EQ(elimination.counts.perturbed, 0);
        EXPECT_EQ(elimination.claim, Report::Claim::None);
    }
};

}

TEST_F(QuasidefiniteTest, Capabilities)
{
    const Pivoting::Capabilities capabilities = brick_.capabilities();
    EXPECT_FALSE(capabilities.delays);
    EXPECT_TRUE(capabilities.perturbs);
    EXPECT_FALSE(capabilities.certified);
}

TEST_F(QuasidefiniteTest, Counts)
{
    for (const System &system : quasidefinite_systems())
    {
        const Index n = system.dense.rows();
        for (const Index summed : {n, n / 2, Index{0}})
        {
            Block front = system.dense;
            const SignList signs = signs_of(front, summed);
            const Elimination elimination = eliminated(front, summed, signs, kSettings);
            EXPECT_EQ(elimination.count, summed);
            EXPECT_EQ(elimination.counts.positive, positive_signs(signs));
            EXPECT_EQ(elimination.counts.negative, summed - positive_signs(signs));
            EXPECT_EQ(elimination.counts.zero, 0);
            EXPECT_EQ(elimination.counts.pairs, 0);
            EXPECT_EQ(to_index(elimination.d.sizes.size()), summed);
            expect_identity(elimination.permutation);
        }
    }
}

TEST_F(QuasidefiniteTest, WrongSign)
{
    for (const System &system : quasidefinite_systems())
    {
        const Index n = system.dense.rows();
        Block front = system.dense;
        SignList signs = signs_of(front, n);
        signs[1] = static_cast<signed char>(-signs[1]);
        const Elimination elimination = eliminated(front, n, signs, kSettings);
        EXPECT_EQ(elimination.count, n);
        EXPECT_GE(elimination.counts.perturbed, 1);
        EXPECT_EQ(elimination.counts.positive, positive_signs(signs));
        EXPECT_EQ(elimination.counts.negative, n - positive_signs(signs));
        EXPECT_EQ(elimination.claim, Report::Claim::Perturbed);
        EXPECT_EQ(elimination.d.main[1], signs[1] * kDelta);
    }
}

TEST_F(QuasidefiniteTest, Lifted)
{
    Block front = front_of(4, {{0, 0, -2.0}, {1, 1, 1e-9}, {2, 2, -0.0}, {3, 3, 0.0}});
    const Elimination elimination = eliminated(front, 4, {1, 1, 1, -1}, kSettings);
    EXPECT_EQ(elimination.count, 4);
    EXPECT_EQ(elimination.counts.perturbed, 4);
    EXPECT_EQ(elimination.counts.positive, 3);
    EXPECT_EQ(elimination.counts.negative, 1);
    EXPECT_EQ(elimination.claim, Report::Claim::Perturbed);
    EXPECT_TRUE(
        std::ranges::equal(elimination.d.main, std::vector{kDelta, kDelta, kDelta, -kDelta}));
}

TEST_F(QuasidefiniteTest, Kept)
{
    Block front = front_of(3, {{0, 0, kDelta}, {1, 1, -kDelta}, {2, 2, -3.0}});
    const Elimination elimination = eliminated(front, 3, {1, -1, -1}, kSettings);
    EXPECT_EQ(elimination.counts.perturbed, 0);
    EXPECT_EQ(elimination.claim, Report::Claim::Exact);
    EXPECT_TRUE(std::ranges::equal(elimination.d.main, std::vector{kDelta, -kDelta, -3.0}));
}

TEST_F(QuasidefiniteTest, Updated)
{
    Block front = front_of(3, {{1, 0, 1.0}, {1, 1, 1.0}, {2, 1, 1.0}, {2, 2, 4.0}});
    const Settings settings{.u = 0.1, .small = 0.0, .delta = 0.5};
    const Elimination elimination = eliminated(front, 3, {1, 1, 1}, settings);
    EXPECT_EQ(elimination.counts.perturbed, 2);
    EXPECT_TRUE(std::ranges::equal(elimination.d.main, std::vector{0.5, 0.5, 2.0}));
    EXPECT_EQ(front.at(1, 0), 2.0);
    EXPECT_EQ(front.at(2, 1), 2.0);
}

TEST_F(QuasidefiniteTest, Wide)
{
    const Block dense = quasidefinite(0, kWide).dense;
    for (const Index summed : {dense.rows(), kPast})
    {
        Block front = dense;
        const Elimination elimination =
            eliminated(front, summed, signs_of(front, summed), kSettings);
        EXPECT_EQ(elimination.count, summed);
        expect_rebuilt(rebuilt(front, elimination), permuted(dense, elimination.permutation));
    }
}

TEST_F(QuasidefiniteTest, Halted)
{
    const Block dense = quasidefinite(0, kWide).dense;
    const Index n = dense.rows();
    Block whole = dense;
    eliminated(whole, kPast, signs_of(dense, kPast), kSettings);
    Block front = dense;
    front.at(kPast, kPast) = kNan;
    const Elimination elimination = eliminated(front, n, signs_of(dense, n), kSettings);
    EXPECT_EQ(elimination.count, kPast);
    EXPECT_EQ(elimination.counts.nonfinite, 1);
    for (Index j = kPast + 1; j < n; ++j)
    {
        EXPECT_TRUE(tolerances_.approx_equal(front.at(j, j), whole.at(j, j))) << j;
    }
}

TEST_F(QuasidefiniteTest, Nonfinite)
{
    expect_stopped(front_of(2, {{0, 0, kNan}, {1, 1, 1.0}}), 2, {1, 1}, 0);
    expect_stopped(front_of(2, {{0, 0, -kInfinity}, {1, 1, 1.0}}), 2, {-1, 1}, 0);
    expect_stopped(front_of(2, {{0, 0, kInfinity}, {1, 1, 1.0}}), 2, {-1, 1}, 0);
    expect_stopped(front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 1, kNan}}), 2, {1, 1}, 1);
    expect_stopped(front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 1, -kInfinity}}), 2, {1, 1}, 1);
    expect_stopped(front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 0, 1.0}, {2, 1, kNan}}),
                   2,
                   {1, 1},
                   1);
    Block front = front_of(3, {{0, 0, 1.0}, {1, 0, kNan}, {1, 1, 1.0}, {2, 2, 1.0}});
    const Elimination elimination = eliminated(front, 3, {1, 1, 1}, kSettings);
    EXPECT_EQ(elimination.counts.nonfinite, 2);
    EXPECT_TRUE(elimination.d.main.empty());
    Block trailing = front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, kNan}});
    const Elimination summed = eliminated(trailing, 2, {1, 1}, kSettings);
    EXPECT_EQ(summed.count, 2);
    EXPECT_EQ(summed.counts.nonfinite, 0);
    EXPECT_EQ(summed.claim, Report::Claim::Exact);
}

TEST_F(QuasidefiniteTest, Overflow)
{
    const Settings settings{.u = 0.1, .small = 0.0, .delta = 1e-300};
    Block small = front_of(2, {{0, 0, 1e-300}, {1, 0, 1e300}, {1, 1, 1.0}});
    EXPECT_EQ(eliminated(small, 2, {1, 1}, settings).count, 0);
    Block lifted = front_of(2, {{0, 0, -1.0}, {1, 0, 1e300}, {1, 1, 1.0}});
    const Elimination stopped = eliminated(lifted, 2, {1, 1}, settings);
    EXPECT_EQ(stopped.count, 0);
    EXPECT_EQ(stopped.counts.perturbed, 0);
    EXPECT_EQ(stopped.counts.nonfinite, 0);
    EXPECT_EQ(stopped.claim, Report::Claim::None);
    EXPECT_EQ(lifted.at(1, 0), 1e300);
    Block huge = front_of(2, {{0, 0, -1e300}, {1, 1, 1.0}});
    const Elimination kept = eliminated(huge, 2, {1, 1}, {.u = 0.1, .small = 0.0, .delta = 1e-10});
    EXPECT_EQ(kept.count, 2);
    EXPECT_EQ(kept.counts.perturbed, 1);
    Block tiny = front_of(1, {{0, 0, kTiniest}});
    const Elimination alone = eliminated(tiny, 1, {1}, {.u = 0.1, .small = 0.0, .delta = kTiniest});
    EXPECT_EQ(alone.count, 1);
    EXPECT_EQ(alone.counts.perturbed, 0);
}

TEST_F(QuasidefiniteTest, Signs)
{
    Block front = front_of(2, {{0, 0, 1.0}, {1, 1, 1.0}});
    brick_.prepare(2);
    EXPECT_EQ(refusal([&] { run(front, 2, {}, kSettings); }),
              "invalid argument: quasidefinite pivoting: needs the expected signs");
    const Elimination none = run(front, 0, {}, kSettings);
    EXPECT_EQ(none.count, 0);
    EXPECT_EQ(none.claim, Report::Claim::Exact);
}

TEST_F(QuasidefiniteTest, Reused)
{
    Block first = front_of(4, {{0, 0, 2.0}, {1, 0, 1.0}, {1, 1, 3.0}, {3, 3, -1.0}});
    Block second = front_of(3, {{0, 0, -5.0}, {1, 1, 1e-12}, {2, 2, 7.0}});
    brick_.prepare(4);
    run(first, 4, {1, 1, 1, -1}, kSettings);
    const Elimination elimination = run(second, 3, {-1, 1, 1}, kSettings);
    expect_identity(elimination.permutation);
    EXPECT_EQ(elimination.permutation.size(), 3);
    EXPECT_TRUE(std::ranges::equal(elimination.d.main, std::vector{-5.0, kDelta, 7.0}));
    EXPECT_TRUE(std::ranges::equal(elimination.d.below, std::vector{0.0, 0.0, 0.0}));
    EXPECT_TRUE(std::ranges::equal(elimination.d.sizes, std::vector<Index>{1, 1, 1}));
}

TEST_F(QuasidefiniteTest, Fresh)
{
    expect_fresh(front_of(3, {{0, 0, -5.0}, {1, 0, 1.0}, {1, 1, 3.0}, {2, 2, 7.0}}), 3, {-1, 1, 1});
}
