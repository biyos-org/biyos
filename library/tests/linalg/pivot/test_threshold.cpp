#include "linalg/pivot/threshold.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "elimination/elimination.hpp"
#include "entries.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Env;
using biyos::ErrorKind;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Elimination;
using biyos::linalg::Native;
using biyos::linalg::Pivoting;
using biyos::linalg::Report;
using biyos::linalg::Threshold;
using biyos::linalg::tile_of;
using biyos::test::Entry;
using biyos::test::failure;
using biyos::test::indefinite;
using biyos::test::Inertia;
using biyos::test::inertia_after;
using biyos::test::largest_multiplier;
using biyos::test::permuted;
using biyos::test::quasidefinite;
using biyos::test::rebuilt;
using biyos::test::singular;
using biyos::test::Sizes;
using biyos::test::System;

using Settings = Pivoting::Settings;

struct Factor
{
    std::vector<Real> main;
    std::vector<Real> below;
    std::vector<Index> sizes;
};

constexpr std::uint64_t kSeeds = 6;
constexpr Real kTiniest = std::numeric_limits<Real>::denorm_min();
constexpr Real kUs[] = {kTiniest, 0.01, 0.1, 0.5};
constexpr Real kSmall = 1e-20;
constexpr Real kLoose = 1e-8;
constexpr Real kDelta = 1e-8;
constexpr Real kTiny = 1e-160;
constexpr Real kZero = 1e-30;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

constexpr Sizes kShapes[] = {
    {.primal = 6, .dual = 4, .links = 2},
    {.primal = 3, .dual = 3, .links = 1},
    {.primal = 9, .dual = 2, .links = 3},
};

Block front_of(Index n, const std::vector<Entry> &entries)
{
    Block front(n, n);
    for (const Entry &entry : entries)
    {
        front.at(entry.row, entry.column) = entry.value;
        front.at(entry.column, entry.row) = entry.value;
    }
    return front;
}

Block pair_of(Real column, Real row)
{
    return front_of(3, {{1, 0, 1.0}, {2, 0, column}, {2, 1, row}});
}

Settings limits(Real u, Real small)
{
    return {.u = u, .small = small, .delta = kDelta};
}

std::vector<System> systems()
{
    std::vector<System> all;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Sizes &sizes : kShapes)
        {
            all.push_back(quasidefinite(seed, sizes));
            all.push_back(indefinite(seed, sizes));
            all.push_back(singular(seed, sizes, 1));
        }
    }
    return all;
}

bool same(const Block &a, const Block &b)
{
    if (a.values().size() != b.values().size())
    {
        return false;
    }
    for (std::size_t k = 0; k < a.values().size(); ++k)
    {
        if (std::bit_cast<std::uint64_t>(a.values()[k]) !=
            std::bit_cast<std::uint64_t>(b.values()[k]))
        {
            return false;
        }
    }
    return true;
}

void expect_identity(std::span<const Index> permutation)
{
    for (std::size_t i = 0; i < permutation.size(); ++i)
    {
        EXPECT_EQ(permutation[i], static_cast<Index>(i));
    }
}

class ThresholdTest : public testing::Test
{
  protected:
    Elimination eliminated(Block &front, Index summed, const Settings &settings)
    {
        brick_.prepare(front.rows());
        return run(front, summed, settings);
    }

    Elimination run(Block &front, Index summed, const Settings &settings)
    {
        return brick_.eliminate(kernel_, {tile_of(front), summed}, {}, settings);
    }

    void expect_reused(Block first, Block second, const Factor &want)
    {
        const Settings settings = limits(0.1, kSmall);
        brick_.prepare(first.rows());
        run(first, first.rows(), settings);
        const Elimination elimination = run(second, second.rows(), settings);
        expect_identity(elimination.permutation);
        EXPECT_TRUE(std::ranges::equal(elimination.d.main, want.main));
        EXPECT_TRUE(std::ranges::equal(elimination.d.below, want.below));
        EXPECT_TRUE(std::ranges::equal(elimination.d.sizes, want.sizes));
    }

    Index count(Block front, Index summed, const Settings &settings)
    {
        return eliminated(front, summed, settings).count;
    }

    void expect_delayed(const Block &front, Index summed, const Settings &settings)
    {
        Block copy = front;
        const Elimination elimination = eliminated(copy, summed, settings);
        EXPECT_EQ(elimination.count, 0);
        EXPECT_TRUE(elimination.d.sizes.empty());
        expect_identity(elimination.permutation);
        EXPECT_TRUE(same(copy, front));
    }

    void unprepared()
    {
        Block front(3, 3);
        brick_.eliminate(kernel_, {tile_of(front), 3}, {}, limits(0.1, kSmall));
    }

    void expect_rebuilt(const Block &have, const Block &want) const
    {
        for (Index j = 0; j < want.columns(); ++j)
        {
            for (Index i = j; i < want.rows(); ++i)
            {
                EXPECT_TRUE(tolerances_.approx_equal(have.at(i, j), want.at(i, j)))
                    << i << ", " << j << ": " << have.at(i, j) << " against " << want.at(i, j);
            }
        }
    }

    Native kernel_;
    Threshold brick_;
    Env env_;
    Tolerances tolerances_{Lookup(env_.options())};
};

}

TEST_F(ThresholdTest, Capabilities)
{
    const Pivoting::Capabilities capabilities = brick_.capabilities();
    EXPECT_TRUE(capabilities.delays);
    EXPECT_FALSE(capabilities.perturbs);
}

TEST_F(ThresholdTest, Inertia)
{
    Index pairs = 0;
    for (const System &system : systems())
    {
        const Index n = system.dense.rows();
        for (const Real u : kUs)
        {
            for (const Index summed : {n, n / 2})
            {
                Block front = system.dense;
                const Elimination elimination = eliminated(front, summed, limits(u, kLoose));
                const Inertia inertia = inertia_after(front, elimination);
                EXPECT_EQ(inertia.positive, system.inertia.positive);
                EXPECT_EQ(inertia.negative, system.inertia.negative);
                EXPECT_EQ(inertia.zero, system.inertia.zero);
                EXPECT_EQ(elimination.claim, Report::Claim::Exact);
                pairs += elimination.counts.pairs;
            }
        }
    }
    EXPECT_GT(pairs, 0);
}

TEST_F(ThresholdTest, Rebuilt)
{
    for (const System &system : systems())
    {
        const Index n = system.dense.rows();
        for (const Index summed : {n, n - 3, 1})
        {
            Block front = system.dense;
            const Elimination elimination = eliminated(front, summed, limits(0.1, kLoose));
            expect_rebuilt(rebuilt(front, elimination),
                           permuted(system.dense, elimination.permutation));
        }
    }
}

TEST_F(ThresholdTest, Multipliers)
{
    for (const System &system : systems())
    {
        for (const Real u : kUs)
        {
            if (u == 0.0)
            {
                continue;
            }
            Block front = system.dense;
            const Elimination elimination = eliminated(front, front.rows(), limits(u, kSmall));
            const Real largest = largest_multiplier(front, elimination);
            EXPECT_TRUE(tolerances_.at_most(largest, 1.0 / u)) << largest << " against " << 1.0 / u;
        }
    }
}

TEST_F(ThresholdTest, Counts)
{
    Block front = front_of(4, {{0, 0, 2.0}, {1, 0, 1.0}, {1, 1, -3.0}, {2, 2, 0.0}, {3, 2, 1.0}});
    const Elimination elimination = eliminated(front, 4, limits(0.1, kSmall));
    EXPECT_EQ(elimination.count, 4);
    EXPECT_EQ(elimination.counts.positive, 2);
    EXPECT_EQ(elimination.counts.negative, 2);
    EXPECT_EQ(elimination.counts.zero, 0);
    EXPECT_EQ(elimination.counts.pairs, 1);
    EXPECT_EQ(elimination.d.sizes.size(), 3);
}

TEST_F(ThresholdTest, Delays)
{
    const Block front =
        front_of(4, {{0, 0, 1e-3}, {1, 1, 1e-3}, {2, 0, 1.0}, {3, 1, 1.0}, {2, 2, 5.0}});
    expect_delayed(front, 2, limits(0.1, kSmall));
    expect_delayed(front_of(3, {{2, 0, 1.0}, {2, 1, 1.0}}), 2, limits(kTiniest, kSmall));
}

TEST_F(ThresholdTest, Dominance)
{
    const Settings settings = limits(0.01, kSmall);
    expect_delayed(
        front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {1, 0, kTiny}, {2, 0, 200.0}, {2, 1, 200.0}}),
        2,
        settings);
    Block dominant =
        front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {1, 0, 4.0}, {2, 0, 200.0}, {2, 1, 200.0}});
    const Elimination elimination = eliminated(dominant, 2, settings);
    EXPECT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.pairs, 1);
}

TEST_F(ThresholdTest, Lopsided)
{
    const Block front =
        front_of(3, {{0, 0, 1.0}, {1, 1, -0.5}, {1, 0, 0.5}, {2, 0, 1.2}, {2, 1, 1.2}});
    expect_delayed(front, 2, limits(0.01, 1.0));
}

TEST_F(ThresholdTest, Rows)
{
    const Settings settings = limits(0.5, 0.0);
    Block first = front_of(4, {{1, 0, 1.0}, {1, 1, 0.9}, {2, 0, 1.5}, {3, 1, 1.0}});
    const Elimination elimination = eliminated(first, 2, settings);
    EXPECT_EQ(elimination.counts.pairs, 0);
    EXPECT_EQ(elimination.permutation[0], 1);
    expect_delayed(front_of(4, {{0, 0, 0.9}, {1, 0, 1.0}, {2, 0, 1.9}, {3, 1, 1.0}}), 2, settings);
}

TEST_F(ThresholdTest, Equal)
{
    const Settings settings = limits(0.01, 1.0);
    Block front = front_of(3, {{0, 0, 1.0}, {1, 1, -1.0}, {1, 0, 1.0}, {2, 0, 1.5}, {2, 1, 1.5}});
    const Elimination elimination = eliminated(front, 2, settings);
    EXPECT_EQ(elimination.counts.pairs, 1);
    expect_identity(elimination.permutation);
}

TEST_F(ThresholdTest, Earlier)
{
    const Block front =
        front_of(3, {{0, 0, 1e-3}, {1, 0, 5.0}, {1, 1, 2.0}, {2, 0, 20.0}, {2, 1, 1.0}});
    expect_delayed(front, 2, limits(0.5, 0.0));
}

TEST_F(ThresholdTest, Outside)
{
    Block front = front_of(3, {{1, 0, 1.0}, {1, 1, 0.9}, {2, 0, 1.5}});
    const Elimination elimination = eliminated(front, 2, limits(0.5, 0.0));
    EXPECT_EQ(elimination.counts.pairs, 1);
    expect_identity(elimination.permutation);
}

TEST_F(ThresholdTest, Partner)
{
    Block front = front_of(4, {{1, 0, 1.0}, {2, 0, 1.5}, {3, 2, 5.0}});
    const Elimination elimination = eliminated(front, 3, limits(0.5, 0.0));
    ASSERT_GE(elimination.count, 2);
    EXPECT_EQ(elimination.d.sizes[0], 2);
    EXPECT_EQ(elimination.permutation[0], 1);
    EXPECT_EQ(elimination.permutation[1], 0);
}

TEST_F(ThresholdTest, Tie)
{
    Block front = front_of(4, {{1, 0, 1.0}, {2, 0, 1.0}, {3, 2, 5.0}});
    const Elimination elimination = eliminated(front, 3, limits(0.5, 0.0));
    ASSERT_GE(elimination.count, 2);
    EXPECT_EQ(elimination.d.sizes[0], 2);
    expect_identity(elimination.permutation.first(2));
}

TEST_F(ThresholdTest, Bounds)
{
    const Settings settings = limits(0.5, 0.0);
    EXPECT_EQ(count(pair_of(1.5, 1.5), 2, settings), 2);
    EXPECT_EQ(count(pair_of(2.0, 1.5), 2, settings), 0);
    EXPECT_EQ(count(pair_of(1.5, 2.0), 2, settings), 0);
}

TEST_F(ThresholdTest, Singular)
{
    const Real small = 1e-3;
    const Block front = front_of(3, {{1, 0, small}, {2, 0, 2.0 * small}, {2, 1, 2.0 * small}});
    expect_delayed(front, 2, limits(kTiniest, small));
}

TEST_F(ThresholdTest, Ties)
{
    const Settings half = limits(0.5, 0.0);
    EXPECT_EQ(count(front_of(2, {{0, 0, 1.0}, {1, 0, 2.0}}), 1, half), 0);
    EXPECT_EQ(count(front_of(2, {{0, 0, 1.0}, {1, 0, 1.9}}), 1, half), 1);
    const Real small = 1e-3;
    const Settings floor = limits(kTiniest, small);
    EXPECT_EQ(count(front_of(2, {{0, 0, small}, {1, 0, 2.0 * small}}), 1, floor), 0);
    Block edge = front_of(2, {{1, 0, small}});
    const Elimination elimination = eliminated(edge, 1, floor);
    EXPECT_EQ(elimination.counts.zero, 1);
}

TEST_F(ThresholdTest, Zeros)
{
    Block front =
        front_of(3, {{0, 0, kZero}, {1, 0, kZero}, {1, 1, -kZero}, {2, 1, kZero}, {2, 2, 4.0}});
    const Elimination elimination = eliminated(front, 2, limits(0.1, kSmall));
    EXPECT_EQ(elimination.count, 2);
    EXPECT_EQ(elimination.counts.zero, 2);
    EXPECT_EQ(elimination.counts.positive, 0);
    EXPECT_EQ(elimination.d.main[0], 0.0);
    EXPECT_EQ(elimination.d.main[1], 0.0);
    EXPECT_EQ(front.at(0, 0), 0.0);
    EXPECT_EQ(front.at(1, 0), 0.0);
    EXPECT_EQ(front.at(1, 1), 0.0);
    EXPECT_EQ(front.at(2, 1), 0.0);
    EXPECT_EQ(front.at(2, 2), 4.0);
}

TEST_F(ThresholdTest, Reused)
{
    const Block paired = front_of(4, {{0, 0, 1.0}, {3, 1, 1.0}, {2, 2, 5.0}, {3, 3, 0.5}});
    const Block leading = front_of(4, {{1, 0, 1.0}, {3, 3, 7.0}});
    const Block plain = front_of(4, {{0, 0, 3.0}, {2, 2, -2.0}, {3, 3, 7.0}});
    const Factor diagonal{.main = {3.0, 0.0, -2.0, 7.0},
                          .below = {0.0, 0.0, 0.0, 0.0},
                          .sizes = {1, 1, 1, 1}};
    expect_reused(paired, plain, diagonal);
    expect_reused(leading, plain, diagonal);
    expect_reused(
        paired,
        leading,
        {.main = {0.0, 0.0, 0.0, 7.0}, .below = {1.0, 0.0, 0.0, 0.0}, .sizes = {2, 1, 1}});
}

TEST_F(ThresholdTest, Asymmetric)
{
    Block front = front_of(4, {{1, 0, 1.0}, {1, 1, 0.5}, {2, 0, 1.9}, {3, 1, 0.9}});
    const Elimination elimination = eliminated(front, 2, limits(0.5, 0.0));
    EXPECT_EQ(elimination.counts.pairs, 1);
    expect_identity(elimination.permutation);
    EXPECT_EQ(elimination.d.main[1], 0.5);
}

TEST_F(ThresholdTest, Nan)
{
    Block front = front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 0, kNan}, {2, 1, 1.0}});
    const Elimination elimination = eliminated(front, 2, limits(0.1, kSmall));
    EXPECT_EQ(elimination.count, 1);
    EXPECT_EQ(elimination.permutation[0], 1);
    Block diagonal = front_of(2, {{0, 0, kNan}, {1, 1, 1.0}});
    EXPECT_EQ(eliminated(diagonal, 1, limits(0.1, kSmall)).count, 0);
    Block middle =
        front_of(3,
                 {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 4.0}, {1, 0, kNan}, {2, 0, 1.0}, {2, 1, 1.0}});
    const Elimination later = eliminated(middle, 3, limits(0.1, kSmall));
    EXPECT_EQ(later.count, 1);
    EXPECT_EQ(later.permutation[0], 2);
}

TEST_F(ThresholdTest, Infinite)
{
    const Settings settings = limits(0.1, kSmall);
    expect_delayed(front_of(2, {{0, 0, kInfinity}, {1, 0, 1.0}, {1, 1, 4.0}}), 1, settings);
    expect_delayed(front_of(3, {{1, 0, -kInfinity}, {2, 0, 1.0}, {2, 1, 1.0}}), 2, settings);
    expect_delayed(front_of(3, {{1, 0, 1.0}, {1, 1, kInfinity}, {2, 1, 1.0}}), 2, settings);
}

TEST_F(ThresholdTest, Nonfinite)
{
    const Settings settings = limits(0.1, kSmall);
    Block below = front_of(3, {{1, 0, -kInfinity}, {2, 0, 1.0}, {2, 1, 1.0}});
    const Elimination stopped = eliminated(below, 2, settings);
    EXPECT_EQ(stopped.counts.nonfinite, 2);
    EXPECT_EQ(stopped.claim, Report::Claim::None);
    Block finite = front_of(3, {{2, 0, 1.0}, {2, 1, 1.0}});
    const Elimination delayed = eliminated(finite, 2, settings);
    EXPECT_EQ(delayed.counts.nonfinite, 0);
    EXPECT_EQ(delayed.claim, Report::Claim::Exact);
    Block diagonal = front_of(2, {{0, 0, kInfinity}, {1, 1, 1.0}});
    EXPECT_EQ(eliminated(diagonal, 2, settings).counts.nonfinite, 1);
    Block outside = front_of(3, {{0, 0, 1.0}, {1, 1, 1.0}, {2, 0, kNan}});
    const Elimination elimination = eliminated(outside, 2, settings);
    EXPECT_EQ(elimination.count, 1);
    EXPECT_EQ(elimination.counts.nonfinite, 1);
    Block middle =
        front_of(3,
                 {{0, 0, 1.0}, {1, 1, 1.0}, {2, 2, 4.0}, {1, 0, kNan}, {2, 0, 1.0}, {2, 1, 1.0}});
    EXPECT_EQ(eliminated(middle, 3, settings).counts.nonfinite, 2);
}

TEST_F(ThresholdTest, Overflow)
{
    const Settings settings = limits(kTiniest, kSmall);
    expect_delayed(front_of(2, {{0, 0, 1e-19}, {1, 0, 1e300}, {1, 1, 1.0}}), 1, settings);
    expect_delayed(front_of(3, {{1, 0, 1e-19}, {2, 0, 1e300}}), 2, settings);
}

TEST_F(ThresholdTest, Unprepared)
{
    const std::string message =
        "internal error: threshold pivoting: was not prepared for the front";
    EXPECT_EQ(failure([this] { unprepared(); }, ErrorKind::Internal), message);
    brick_.prepare(2);
    EXPECT_EQ(failure([this] { unprepared(); }, ErrorKind::Internal), message);
}
