#include "core/numbers.hpp"
#include "elimination/elimination.hpp"
#include "entries.hpp"
#include "harness.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/window.hpp"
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
using biyos::linalg::Front;
using biyos::linalg::Pivoting;
using biyos::linalg::Threshold;
using biyos::linalg::tile_of;
using biyos::linalg::Window;
using biyos::test::badly_scaled;
using biyos::test::Entry;
using biyos::test::front_of;
using biyos::test::Harness;
using biyos::test::indefinite;
using biyos::test::Inertia;
using biyos::test::inertia_after;
using biyos::test::kDelta;
using biyos::test::kMild;
using biyos::test::kWide;
using biyos::test::largest_multiplier;
using biyos::test::permuted;
using biyos::test::quasidefinite;
using biyos::test::rebuilt;
using biyos::test::singular;
using biyos::test::System;

using Settings = Pivoting::Settings;

constexpr Index kSummed[] = {90, 70, 40};
constexpr Real kUs[] = {0.01, 0.1, 0.5};
constexpr std::uint64_t kSeeds = 3;
constexpr Real kStrict = 0.5;
constexpr Real kSmall = 1e-8;
constexpr Index kHeld = Window::kPending + 8;
constexpr Index kFaint = 4;

Settings limits(Real u, Real small)
{
    return {.u = u, .small = small, .delta = kDelta};
}

std::vector<System> wide_systems()
{
    std::vector<System> all;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        all.push_back(quasidefinite(seed, kWide));
        all.push_back(indefinite(seed, kWide));
        all.push_back(singular(seed, kWide, 2));
    }
    return all;
}

Block falling()
{
    const Index outside = kHeld + 1 + kFaint;
    std::vector<Entry> entries{{0, 0, 1.0}, {kHeld, 0, 2.0}, {kHeld, kHeld, 4.0}};
    for (Index c = 1; c < kHeld; ++c)
    {
        entries.push_back({outside, c, 1.0});
    }
    for (Index c = kHeld + 1; c < outside; ++c)
    {
        entries.push_back({c, 0, 0.9 * kSmall});
        entries.push_back({c, c, 1.2 * kSmall});
    }
    return front_of(outside + 1, entries);
}

Block rest_of(const Block &front, Index count)
{
    const Index size = front.rows() - count;
    Block rest(size, size);
    for (Index j = 0; j < size; ++j)
    {
        for (Index i = j; i < size; ++i)
        {
            rest.at(i, j) = front.at(count + i, count + j);
        }
    }
    return rest;
}

class DelayTest : public Harness<Threshold>
{
  protected:
    std::vector<Index> order_of(Block front, Index summed, Index delayed)
    {
        brick_.prepare(front.rows());
        const Front given{.values = tile_of(front), .summed = summed, .delayed = delayed};
        const Elimination elimination =
            brick_.eliminate(kernel_, given, {}, limits(0.01, kSmall * kSmall));
        EXPECT_EQ(elimination.count, summed);
        return {elimination.permutation.begin(), elimination.permutation.end()};
    }

    void expect_refused(const Block &front, Index count, Index summed, const Settings &settings)
    {
        Block rest = rest_of(front, count);
        EXPECT_EQ(eliminated(rest, summed - count, settings).count, 0);
    }
};

}

TEST_F(DelayTest, Waiting)
{
    Block front = front_of(4, {{0, 0, 1.0}, {1, 0, 0.9}, {1, 1, -0.9}, {2, 2, 1.0}, {3, 0, 2.0}});
    const Elimination elimination = eliminated(front, 3, limits(0.5, 0.0));
    ASSERT_EQ(elimination.count, 3);
    EXPECT_EQ(elimination.permutation[0], 1);
    EXPECT_EQ(elimination.permutation[1], 0);
    EXPECT_EQ(elimination.permutation[2], 2);
}

TEST_F(DelayTest, Ahead)
{
    const Block front =
        front_of(4,
                 {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 1e-12}, {2, 0, 1.0}, {2, 1, 1.0}, {3, 3, 1.0}});
    EXPECT_EQ(order_of(front, 4, 0), (std::vector<Index>{0, 1, 2, 3}));
    EXPECT_EQ(order_of(front, 4, 2), (std::vector<Index>{3, 0, 2, 1}));
}

TEST_F(DelayTest, Best)
{
    const Block front = front_of(4,
                                 {{0, 0, 1.0},
                                  {1, 1, 1.0},
                                  {2, 2, 1e-12},
                                  {3, 3, 1e-12},
                                  {2, 0, 0.5},
                                  {3, 0, 1.0},
                                  {2, 1, 1.0},
                                  {3, 1, 1.0}});
    EXPECT_EQ(order_of(front, 4, 2), (std::vector<Index>{0, 3, 1, 2}));
}

TEST_F(DelayTest, Renewed)
{
    const Block front = front_of(5,
                                 {{0, 0, 1.0},
                                  {1, 1, 1.0},
                                  {2, 2, 1e-12},
                                  {3, 3, 1e-12},
                                  {2, 0, 1.0},
                                  {3, 0, 0.7},
                                  {4, 0, 1.0},
                                  {3, 1, 0.72},
                                  {4, 2, -0.99}});
    EXPECT_EQ(order_of(front, 4, 2), (std::vector<Index>{0, 3, 1, 2}));
}

TEST_F(DelayTest, Lapsed)
{
    const Block front = front_of(4, {{0, 0, 4.0}, {1, 0, 0.5}, {3, 0, -1.0}, {3, 2, -2.0}});
    EXPECT_EQ(order_of(front, 4, 3), (std::vector<Index>{0, 1, 3, 2}));
}

TEST_F(DelayTest, Turned)
{
    const Block front = front_of(4, {{1, 0, -1e-4}, {3, 1, -2.0}, {3, 2, -4.0}, {3, 3, 4.0}});
    EXPECT_EQ(order_of(front, 4, 0), (std::vector<Index>{2, 3, 0, 1}));
}

TEST_F(DelayTest, Reread)
{
    const Block front = front_of(4, {{1, 0, 1.0}, {2, 0, 0.01}, {3, 1, 0.01}});
    EXPECT_EQ(order_of(front, 4, 2), (std::vector<Index>{0, 1, 2, 3}));
}

TEST_F(DelayTest, Floor)
{
    Block front = front_of(4,
                           {{0, 0, 1.03},
                            {1, 0, 1.4},
                            {2, 0, 1.0},
                            {3, 0, 106.0},
                            {1, 1, 2.0},
                            {3, 1, 150.0},
                            {2, 2, 1.0}});
    const Elimination elimination = eliminated(front, 3, limits(0.01, 0.1));
    ASSERT_EQ(elimination.count, 3);
    EXPECT_EQ(elimination.counts.pairs, 0);
    EXPECT_EQ(elimination.permutation[1], 2);
}

TEST_F(DelayTest, Once)
{
    const Block front = front_of(
        6,
        {{1, 1, -0.01}, {2, 0, -1e-5}, {4, 2, 0.01}, {4, 3, -4.0}, {5, 0, -1e-4}, {5, 1, -0.01}});
    EXPECT_EQ(order_of(front, 5, 3), (std::vector<Index>{1, 3, 4, 0, 2}));
}

TEST_F(DelayTest, Falling)
{
    Block front = falling();
    const Elimination elimination = eliminated(front, front.rows() - 1, limits(0.5, kSmall));
    EXPECT_EQ(elimination.count, 2 + kFaint);
    EXPECT_EQ(elimination.counts.zero, 1);
    EXPECT_EQ(elimination.permutation[0], kHeld);
    EXPECT_EQ(elimination.permutation[1], 0);
}

TEST_F(DelayTest, Tied)
{
    const std::vector<Entry> entries{
        {2, 0, 1.5},
        {3, 0, 2.0},
        {4, 0, 10.0},
        {2, 1, 1.0},
        {3, 1, 1.0},
        {4, 3, 10.0},
    };
    Block front = front_of(5, entries);
    const Elimination elimination = eliminated(front, 4, limits(0.5, 0.0));
    ASSERT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.permutation[0], 1);
    EXPECT_EQ(elimination.permutation[1], 2);
}

TEST_F(DelayTest, Rebuilt)
{
    for (const System &system : wide_systems())
    {
        for (const Index summed : kSummed)
        {
            Block front = system.dense;
            const Elimination elimination = eliminated(front, summed, limits(0.1, kSmall));
            expect_rebuilt(rebuilt(front, elimination),
                           permuted(system.dense, elimination.permutation));
        }
    }
}

TEST_F(DelayTest, Inertia)
{
    for (const System &system : wide_systems())
    {
        for (const Index summed : kSummed)
        {
            Block front = system.dense;
            const Elimination elimination = eliminated(front, summed, limits(0.1, kSmall));
            const Inertia inertia = inertia_after(front, elimination);
            EXPECT_EQ(inertia.positive, system.inertia.positive);
            EXPECT_EQ(inertia.negative, system.inertia.negative);
            EXPECT_EQ(inertia.zero, system.inertia.zero);
        }
    }
}

TEST_F(DelayTest, Left)
{
    Index left = 0;
    for (const System &system : wide_systems())
    {
        const System scaled = badly_scaled(system, 1, kMild);
        for (const Real u : kUs)
        {
            for (const Index summed : kSummed)
            {
                const Settings settings = limits(u, kSmall);
                Block front = scaled.dense;
                const Elimination elimination = eliminated(front, summed, settings);
                const Real largest = largest_multiplier(front, elimination);
                EXPECT_TRUE(tolerances_.at_most(largest, 1.0 / u)) << largest << " at " << u;
                expect_refused(front, elimination.count, summed, settings);
                left += summed - elimination.count;
            }
        }
    }
    EXPECT_GT(left, Window::kPending);
}

TEST_F(DelayTest, Narrow)
{
    Index left = 0;
    for (const System &system : wide_systems())
    {
        const System scaled = badly_scaled(system, 1, kMild);
        for (const Index summed : kSummed)
        {
            left += expect_narrow(scaled.dense, summed, {}, limits(kStrict, kSmall));
        }
    }
    EXPECT_GT(left, 0);
}
