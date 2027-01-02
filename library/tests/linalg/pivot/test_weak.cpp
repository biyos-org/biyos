#include "core/numbers.hpp"
#include "elimination/elimination.hpp"
#include "entries.hpp"
#include "harness.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Elimination;
using biyos::linalg::Pivoting;
using biyos::linalg::Threshold;
using biyos::test::badly_scaled;
using biyos::test::bits_of;
using biyos::test::Entry;
using biyos::test::front_of;
using biyos::test::Harness;
using biyos::test::kDelta;
using biyos::test::kMild;
using biyos::test::largest_multiplier;
using biyos::test::mixed_systems;
using biyos::test::permuted;
using biyos::test::rebuilt;
using biyos::test::System;

using Settings = Pivoting::Settings;

constexpr std::uint64_t kSeed = 1;
constexpr Real kStrict = 0.01;
constexpr Real kWeak = 1e-6;
constexpr Settings kDelaying{.u = kStrict, .small = 1e-14, .delta = kDelta};
constexpr Settings kYielding{.u = kStrict, .small = 1e-14, .delta = kDelta, .weak = kWeak};

Block refusing(Real first, Real second)
{
    const std::vector<Entry> entries{{0, 0, first}, {3, 0, 1.0}, {1, 1, second}, {3, 1, 1.0}};
    return front_of(4, entries);
}

class WeakTest : public Harness<Threshold>
{
};

}

TEST_F(WeakTest, Taken)
{
    Block delayed = refusing(1e-4, 1e-3);
    EXPECT_EQ(eliminated(delayed, 2, kDelaying).count, 0);
    Block front = refusing(1e-4, 1e-3);
    const Elimination elimination = eliminated(front, 2, kYielding);
    EXPECT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.weak, 2);
    EXPECT_EQ(elimination.counts.positive, 2);
}

TEST_F(WeakTest, Strict)
{
    Block front = refusing(1e-4, 1.0);
    const Elimination elimination = eliminated(front, 2, kYielding);
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.permutation[0], 1);
    EXPECT_EQ(elimination.counts.weak, 1);
}

TEST_F(WeakTest, Least)
{
    Block front = refusing(1e-4, 1e-3);
    const Elimination elimination = eliminated(front, 2, kYielding);
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.permutation[0], 1);
}

TEST_F(WeakTest, Current)
{
    const std::vector<Entry> entries{{0, 0, 1e-4},
                                     {2, 0, 0.05},
                                     {3, 0, 1.0},
                                     {1, 1, 1e-3},
                                     {3, 1, 1.0},
                                     {2, 2, 1.0}};
    Block front = front_of(4, entries);
    const Elimination elimination = eliminated(front, 3, kYielding);
    ASSERT_EQ(elimination.count, 3);
    EXPECT_EQ(elimination.counts.weak, 2);
    EXPECT_EQ(elimination.permutation[0], 2);
    EXPECT_EQ(elimination.permutation[1], 0);
}

TEST_F(WeakTest, Lapsed)
{
    const std::vector<Entry> entries{{0, 0, 0.013},
                                     {1, 0, 0.1},
                                     {2, 0, 2.0},
                                     {3, 0, 1.9},
                                     {1, 1, -1.0},
                                     {2, 1, -10.0},
                                     {3, 1, 10.0}};
    Block front = front_of(4, entries);
    const Elimination elimination = eliminated(front, 2, kYielding);
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.weak, 1);
    EXPECT_EQ(elimination.permutation[0], 1);
}

TEST_F(WeakTest, Last)
{
    const std::vector<Entry> entries{
        {0, 0, 0.013},
        {3, 0, 0.12},
        {6, 0, 2.0},
        {7, 0, 1.9},
        {1, 1, 1.2},
        {2, 1, 1.0},
        {3, 1, 1.2},
        {4, 1, 130.0},
        {2, 2, 1.2},
        {3, 2, -1.2},
        {5, 2, 130.0},
        {3, 3, 1.2},
        {6, 3, 20.0},
    };
    Block front = front_of(8, entries);
    const Elimination elimination = eliminated(front, 4, kYielding);
    ASSERT_EQ(elimination.count, 4);
    EXPECT_EQ(elimination.counts.weak, 1);
    EXPECT_EQ(elimination.counts.pairs, 1);
    EXPECT_EQ(elimination.permutation[0], 3);
    EXPECT_EQ(elimination.permutation[3], 0);
}

TEST_F(WeakTest, Graded)
{
    Block front = front_of(3, {{0, 0, 0.0099}, {1, 0, 1.0}, {2, 0, 0.5}, {2, 1, 90.0}});
    const Elimination elimination = eliminated(front, 2, kYielding);
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.weak, 0);
    EXPECT_EQ(elimination.counts.pairs, 1);
    EXPECT_EQ(elimination.permutation[0], 0);
}

TEST_F(WeakTest, Growth)
{
    Block front =
        front_of(7, {{1, 0, 1.0}, {4, 0, 1.0}, {5, 1, 1000.0}, {2, 2, 0.0667}, {6, 2, 10.0}});
    const Elimination elimination = eliminated(front, 3, kYielding);
    ASSERT_EQ(elimination.count, 3);
    EXPECT_EQ(elimination.permutation[0], 2);
}

TEST_F(WeakTest, Pair)
{
    const std::vector<Entry> entries{{1, 0, 1e-3}, {2, 0, 1.0}, {2, 1, 1.0}};
    Block front = front_of(3, entries);
    const Elimination elimination = eliminated(front, 2, kYielding);
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.pairs, 1);
    EXPECT_EQ(elimination.counts.weak, 1);
}

TEST_F(WeakTest, Refused)
{
    Block front = refusing(1e-7, 0.0);
    const Elimination elimination = eliminated(front, 2, kYielding);
    EXPECT_EQ(elimination.count, 0);
    EXPECT_EQ(elimination.counts.weak, 0);
}

TEST_F(WeakTest, Unused)
{
    int compared = 0;
    for (const System &system : mixed_systems())
    {
        Block strict = system.dense;
        Block front = system.dense;
        const Index summed = front.rows();
        const Elimination want = eliminated(strict, summed, kDelaying);
        if (want.count < summed)
        {
            continue;
        }
        ++compared;
        EXPECT_EQ(eliminated(front, summed, kYielding).counts.weak, 0);
        EXPECT_EQ(bits_of(front), bits_of(strict));
    }
    EXPECT_GT(compared, 0);
}

TEST_F(WeakTest, Bounded)
{
    Index weak = 0;
    for (const System &system : mixed_systems())
    {
        const Block given = badly_scaled(system, kSeed, kMild).dense;
        Block front = given;
        const Elimination elimination = eliminated(front, given.rows() / 2, kYielding);
        weak += elimination.counts.weak;
        EXPECT_LE(largest_multiplier(front, elimination), 1.0 / kWeak);
    }
    EXPECT_GT(weak, 0);
}
