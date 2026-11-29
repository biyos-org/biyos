#include "linalg/dense/parts.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "held.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::backward;
using biyos::linalg::Block;
using biyos::linalg::divide;
using biyos::linalg::forward;
using biyos::linalg::Ldl;
using biyos::linalg::ldl_for;
using biyos::linalg::pivot_order;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::Workspace;
using biyos::linalg::workspace_for;
using biyos::test::badly_scaled;
using biyos::test::held;
using biyos::test::indefinite;
using biyos::test::kMild;
using biyos::test::quasidefinite;
using biyos::test::refusal;
using biyos::test::Sizes;
using biyos::test::System;

constexpr Sizes kSizes{.primal = 30, .dual = 12, .links = 3};
constexpr std::uint64_t kSeeds = 4;
constexpr Index kSides = 3;

std::vector<Block> family(std::uint64_t seed)
{
    const System system = indefinite(seed, kSizes);
    return {system.dense,
            badly_scaled(system, seed, kMild).dense,
            quasidefinite(seed, kSizes).dense,
            indefinite(seed, {.primal = 8, .dual = 8, .links = 2}).dense};
}

Block sides(Index n, Index count)
{
    Block b(n, count);
    for (Index j = 0; j < count; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            b.at(i, j) = 1.0 + static_cast<Real>((i * 5 + j * 3) % 7) / 2.0;
        }
    }
    return b;
}

Block product(const Block &a, const Block &x)
{
    Block y(a.rows(), x.columns());
    for (Index j = 0; j < x.columns(); ++j)
    {
        for (Index k = 0; k < a.columns(); ++k)
        {
            for (Index i = 0; i < a.rows(); ++i)
            {
                y.at(i, j) += a.at(i, k) * x.at(k, j);
            }
        }
    }
    return y;
}

Block transposed(const Block &a)
{
    Block t(a.columns(), a.rows());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            t.at(j, i) = a.at(i, j);
        }
    }
    return t;
}

Block unit_lower(const Ldl &ldl)
{
    const Index n = ldl.factors.rows();
    Block l(n, n);
    for (Index j = 0; j < n; ++j)
    {
        l.at(j, j) = 1.0;
        for (Index i = j + 1; i < n; ++i)
        {
            l.at(i, j) = ldl.factors.at(i, j);
        }
    }
    return l;
}

Block diagonal_of(const Ldl &ldl)
{
    const Index n = ldl.factors.rows();
    Block d(n, n);
    Index k = 0;
    while (k < n)
    {
        d.at(k, k) = ldl.factors.at(k, k);
        if (ldl.pivots[to_size(k)] > 0)
        {
            ++k;
            continue;
        }
        d.at(k + 1, k + 1) = ldl.factors.at(k + 1, k + 1);
        d.at(k + 1, k) = ldl.subdiagonal[to_size(k)];
        d.at(k, k + 1) = ldl.subdiagonal[to_size(k)];
        k += 2;
    }
    return d;
}

bool is_paired(Index pivot)
{
    return pivot < 0;
}

std::vector<Index> order_of(const Ldl &ldl)
{
    std::vector<Index> order(ldl.pivots.size());
    pivot_order(ldl, order);
    return order;
}

Block gathered(const Block &a, std::span<const Index> order)
{
    Block p(a.rows(), a.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            p.at(i, j) = a.at(order[to_size(i)], j);
        }
    }
    return p;
}

Block scattered(const Block &a, std::span<const Index> order)
{
    Block p(a.rows(), a.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            p.at(order[to_size(i)], j) = a.at(i, j);
        }
    }
    return p;
}

Block symmetric_gathered(const Block &a, std::span<const Index> order)
{
    return transposed(gathered(transposed(gathered(a, order)), order));
}

class PartTest : public testing::Test
{
  protected:
    Ldl factored(const Block &a)
    {
        Ldl ldl = ldl_for(a.rows());
        Workspace work = workspace_for(a.rows());
        biyos::linalg::factor(a, ldl, work, timing_);
        return ldl;
    }

    Block forwarded(const Ldl &ldl, Block b)
    {
        forward(ldl, tile_of(b), timing_);
        return b;
    }

    void forwarded(const Ldl &ldl, Tile<Real> b) { forward(ldl, b, timing_); }

    Block divided(const Ldl &ldl, Block b)
    {
        divide(ldl, tile_of(b), timing_);
        return b;
    }

    Block backwarded(const Ldl &ldl, Block b)
    {
        backward(ldl, tile_of(b), timing_);
        return b;
    }

    void backwarded(const Ldl &ldl, Tile<Real> b) { backward(ldl, b, timing_); }

    Block solved(const Ldl &ldl, Block b)
    {
        biyos::linalg::solve(ldl, b, timing_);
        return b;
    }

    void expect_close(const Block &a, const Block &b) const;
    std::int64_t timed(std::string_view name) const;

  private:
    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
};

void PartTest::expect_close(const Block &a, const Block &b) const
{
    ASSERT_EQ(a.rows(), b.rows());
    ASSERT_EQ(a.columns(), b.columns());
    for (Index j = 0; j < a.columns(); ++j)
    {
        for (Index i = 0; i < a.rows(); ++i)
        {
            EXPECT_TRUE(tolerances_.approx_equal(a.at(i, j), b.at(i, j)))
                << i << " " << j << " " << a.at(i, j) << " " << b.at(i, j);
        }
    }
}

std::int64_t PartTest::timed(std::string_view name) const
{
    std::int64_t count = 0;
    for (const TimingTree::Node &node : tree_.nodes())
    {
        count += node.name == name ? node.count : 0;
    }
    return count;
}

}

TEST_F(PartTest, Order)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const Block &a : family(seed))
        {
            const Ldl ldl = factored(a);
            const Block l = unit_lower(ldl);
            const Block ldlt = product(product(l, diagonal_of(ldl)), transposed(l));
            expect_close(ldlt, symmetric_gathered(a, order_of(ldl)));
        }
    }
}

TEST_F(PartTest, Lower)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const Block &a : family(seed))
        {
            const Ldl ldl = factored(a);
            const Block b = sides(a.rows(), kSides);
            const Block y = forwarded(ldl, b);
            expect_close(scattered(product(unit_lower(ldl), y), order_of(ldl)), b);
        }
    }
}

TEST_F(PartTest, Diagonal)
{
    std::ptrdiff_t pairs = 0;
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const Block &a : family(seed))
        {
            const Ldl ldl = factored(a);
            const Block b = sides(a.rows(), kSides);
            expect_close(product(diagonal_of(ldl), divided(ldl, b)), b);
            pairs += std::ranges::count_if(ldl.pivots, is_paired);
        }
    }
    EXPECT_GT(pairs, 0);
}

TEST_F(PartTest, Upper)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const Block &a : family(seed))
        {
            const Ldl ldl = factored(a);
            const Block b = sides(a.rows(), kSides);
            const Block x = backwarded(ldl, b);
            expect_close(product(transposed(unit_lower(ldl)), gathered(x, order_of(ldl))), b);
        }
    }
}

TEST_F(PartTest, Composed)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        for (const Block &a : family(seed))
        {
            const Ldl ldl = factored(a);
            const Block b = sides(a.rows(), kSides);
            const Block x = backwarded(ldl, divided(ldl, forwarded(ldl, b)));
            expect_close(x, solved(ldl, b));
            expect_close(product(a, x), b);
        }
    }
}

TEST_F(PartTest, Panel)
{
    const Block a = indefinite(2, kSizes).dense;
    const Index n = a.rows();
    const Ldl ldl = factored(a);
    const Block b = sides(n, 4);
    Block x = b;
    forwarded(ldl, tile_of(x).part(0, 1, {n, 2}));
    EXPECT_EQ(held(std::as_const(x).column(0)), held(b.column(0)));
    EXPECT_EQ(held(std::as_const(x).column(3)), held(b.column(3)));
    Block both(n, 2);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            both.at(i, j) = x.at(i, j + 1);
        }
    }
    Block middle(n, 2);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            middle.at(i, j) = b.at(i, j + 1);
        }
    }
    expect_close(both, forwarded(ldl, middle));
}

TEST_F(PartTest, Stride)
{
    const Block a = indefinite(2, kSizes).dense;
    const Index n = a.rows();
    const Ldl ldl = factored(a);
    const Block b = sides(n + 2, 2);
    Block x = b;
    forwarded(ldl, tile_of(x).part(1, 0, {n, 2}));
    backwarded(ldl, tile_of(x).part(1, 0, {n, 2}));
    Block inner(n, 2);
    for (Index j = 0; j < 2; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            inner.at(i, j) = b.at(i + 1, j);
        }
    }
    const Block expected = backwarded(ldl, forwarded(ldl, inner));
    for (Index j = 0; j < 2; ++j)
    {
        EXPECT_EQ(x.at(0, j), b.at(0, j));
        EXPECT_EQ(x.at(n + 1, j), b.at(n + 1, j));
        for (Index i = 0; i < n; ++i)
        {
            inner.at(i, j) = x.at(i + 1, j);
        }
    }
    expect_close(inner, expected);
}

TEST_F(PartTest, Empty)
{
    const Ldl ldl = factored(Block(0, 0));
    EXPECT_TRUE(order_of(ldl).empty());
    EXPECT_EQ(forwarded(ldl, Block(0, 2)).columns(), 2);
    EXPECT_EQ(divided(ldl, Block(0, 2)).columns(), 2);
    EXPECT_EQ(backwarded(ldl, Block(0, 2)).columns(), 2);
    const Ldl one = factored(sides(1, 1));
    EXPECT_EQ(forwarded(one, Block(1, 0)).columns(), 0);
    EXPECT_EQ(divided(one, Block(1, 0)).columns(), 0);
    EXPECT_EQ(backwarded(one, Block(1, 0)).columns(), 0);
}

TEST_F(PartTest, Timed)
{
    const Ldl ldl = factored(sides(1, 1));
    forwarded(ldl, Block(1, 1));
    EXPECT_EQ(timed("forward"), 1);
    divided(ldl, Block(1, 1));
    EXPECT_EQ(timed("divide"), 1);
    backwarded(ldl, Block(1, 1));
    EXPECT_EQ(timed("backward"), 1);
}

TEST_F(PartTest, Refusal)
{
    const Ldl ldl = factored(Block(2, 2));
    const std::string wrong = "invalid argument: ldl: right side of 3 rows against 2 columns";
    EXPECT_EQ(refusal([&] { forwarded(ldl, Block(3, 1)); }), wrong);
    EXPECT_EQ(refusal([&] { divided(ldl, Block(3, 1)); }), wrong);
    EXPECT_EQ(refusal([&] { backwarded(ldl, Block(3, 1)); }), wrong);
    std::vector<Index> order(3);
    EXPECT_EQ(refusal([&] { pivot_order(ldl, order); }),
              "invalid argument: ldl: order of 3 for 2 pivots");
}
