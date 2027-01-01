#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/sparse/block.hpp"
#include "solutions.hpp"
#include "systems.hpp"
#include "tiles/tiles.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

namespace biyos::test
{

using SignList = std::vector<signed char>;

inline constexpr signed char kPlus = 1;
inline constexpr signed char kMinus = -1;
inline constexpr Real kDelta = 1e-8;
inline constexpr Sizes kWide{.primal = 60, .dual = 30, .links = 3};
inline constexpr linalg::Pivoting::Settings kSettings{.u = 0.1, .small = 1e-20, .delta = kDelta};

std::vector<System> quasidefinite_systems();
std::vector<System> mixed_systems();
SignList signs_of(const linalg::Block &front, Index summed);
void expect_identity(std::span<const Index> permutation);
void expect_rebuilt(const Tolerances &tolerances,
                    const linalg::Block &have,
                    const linalg::Block &want);

template <typename Pivot> class Harness : public testing::Test
{
  protected:
    using Settings = linalg::Pivoting::Settings;
    using Elimination = linalg::Elimination;
    using Block = linalg::Block;

    Elimination eliminated(Block &front, Index summed, const Settings &settings)
    {
        return eliminated(front, summed, {}, settings);
    }

    Elimination eliminated(Block &front,
                           Index summed,
                           const SignList &signs,
                           const Settings &settings)
    {
        brick_.prepare(front.rows());
        return run(front, summed, signs, settings);
    }

    Elimination run(Block &front, Index summed, const Settings &settings)
    {
        return run(front, summed, {}, settings);
    }

    Elimination run(Block &front, Index summed, const SignList &signs, const Settings &settings)
    {
        return brick_.eliminate(kernel_, {linalg::tile_of(front), summed}, signs, settings);
    }

    void expect_fresh(const Block &front, Index summed, const SignList &signs)
    {
        Block first = front;
        Block second = front;
        const std::unique_ptr<linalg::Pivoting> fresh = brick_.fresh();
        ASSERT_NE(dynamic_cast<const Pivot *>(fresh.get()), nullptr);
        const Elimination want = eliminated(first, summed, signs, kSettings);
        fresh->prepare(front.rows());
        const Elimination have =
            fresh->eliminate(kernel_, {linalg::tile_of(second), summed}, signs, kSettings);
        EXPECT_EQ(have.count, want.count);
        EXPECT_EQ(bits_of(second), bits_of(first));
    }

    Index expect_narrow(const Block &front,
                        Index summed,
                        const SignList &signs,
                        const Settings &settings)
    {
        Block whole = front;
        Block narrow = leading(front, summed);
        const Elimination want = eliminated(whole, summed, signs, settings);
        const std::vector<Index> permutation(want.permutation.begin(), want.permutation.end());
        const Index count = want.count;
        const Elimination have = eliminated(narrow, summed, signs, settings);
        EXPECT_EQ(have.count, count);
        EXPECT_TRUE(std::ranges::equal(have.permutation, permutation));
        expect_same(narrow, leading(whole, summed));
        return summed - count;
    }

    void expect_rebuilt(const Block &have, const Block &want) const
    {
        test::expect_rebuilt(tolerances_, have, want);
    }

    linalg::Native kernel_;
    Pivot brick_;
    Env env_;
    Tolerances tolerances_{Lookup(env_.options())};
};

}
