#include "linalg/dense/cholesky.hpp"

#include "bounds.hpp"
#include "core/numbers.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "spectrum.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::cholesky;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::all_missing;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::gamma;
using biyos::test::refusal;
using biyos::test::scaled;
using biyos::test::with_spectrum;

constexpr Index kRoundings = 3;
constexpr Index kSpare = 4;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr Real kPower = 0x1p498;
constexpr Real kRoot = 0x1p249;

Block definite(Index n, std::uint64_t seed)
{
    Engine engine(seed);
    Block b(n, n);
    for (Real &value : b.values())
    {
        value = dyadic(engine);
    }
    Block a(n, n);
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = j; i < n; ++i)
        {
            Real sum = i == j ? 1.0 : 0.0;
            for (Index k = 0; k < n; ++k)
            {
                sum += b.at(i, k) * b.at(j, k);
            }
            a.at(i, j) = sum;
            a.at(j, i) = sum;
        }
    }
    return a;
}

Block filled(Index rows, Index columns, Real value)
{
    Block a(rows, columns);
    std::ranges::fill(a.values(), value);
    return a;
}

Block square(Index n, const std::vector<Real> &values)
{
    Block a(n, n);
    std::ranges::copy(values, a.values().begin());
    return a;
}

Block factor_of(const Block &a)
{
    Block lower(a.rows(), a.columns());
    EXPECT_TRUE(cholesky(tile_of(a), tile_of(lower)));
    return lower;
}

bool refuses(const Block &a)
{
    Block lower = filled(a.rows(), a.columns(), 1.0);
    const bool good = cholesky(tile_of(a), tile_of(lower));
    EXPECT_TRUE(good || all_missing(lower.values()));
    return !good;
}

Index backward_violations(const Block &a, const Block &lower)
{
    const Index n = a.rows();
    const Real allowance = gamma(kRoundings * n + kSpare);
    Index violations = 0;
    for (Index j = 0; j < n; ++j)
    {
        for (Index i = 0; i < n; ++i)
        {
            Real product = 0.0;
            Real magnitude = 0.0;
            for (Index k = 0; k <= j; ++k)
            {
                product += lower.at(i, k) * lower.at(j, k);
                magnitude += std::abs(lower.at(i, k)) * std::abs(lower.at(j, k));
            }
            const bool upper = i < j && std::bit_cast<std::uint64_t>(lower.at(i, j)) != 0;
            const bool far = std::abs(a.at(i, j) - product) > allowance * magnitude;
            violations += upper || (i >= j && far) ? 1 : 0;
        }
    }
    return violations;
}

bool same(const Block &a, const Block &b)
{
    for (std::size_t k = 0; k < a.values().size(); ++k)
    {
        const auto left = std::bit_cast<std::uint64_t>(a.values()[k]);
        const auto right = std::bit_cast<std::uint64_t>(b.values()[k]);
        if (left != right)
        {
            return false;
        }
    }
    return a.rows() == b.rows() && a.columns() == b.columns();
}

}

TEST(CholeskyTest, Definite)
{
    for (const Index n : {2, 3, 5, 21, 64, 65, 129})
    {
        for (std::uint64_t seed = 1; seed <= 2; ++seed)
        {
            SCOPED_TRACE(n);
            const Block a = definite(n, seed);
            EXPECT_EQ(backward_violations(a, factor_of(a)), 0);
        }
    }
}

TEST(CholeskyTest, Graded)
{
    std::vector<Real> values(85);
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        values[k] = std::ldexp(1.0, -static_cast<int>(k) / 2);
    }
    const Block a = with_spectrum(values, 7);
    EXPECT_EQ(backward_violations(a, factor_of(a)), 0);
}

TEST(CholeskyTest, Empty)
{
    Block a(0, 0);
    Block lower(0, 0);
    EXPECT_TRUE(cholesky(tile_of(a), tile_of(lower)));
}

TEST(CholeskyTest, Single)
{
    EXPECT_EQ(factor_of(square(1, {4.0})).at(0, 0), 2.0);
    EXPECT_TRUE(refuses(square(1, {-1.0})));
    EXPECT_TRUE(refuses(square(1, {0.0})));
}

TEST(CholeskyTest, Indefinite)
{
    EXPECT_TRUE(refuses(with_spectrum(std::vector<Real>{1.0, 2.0, -0.5, 3.0}, 3)));
    EXPECT_TRUE(refuses(with_spectrum(std::vector<Real>(21, -1.0), 4)));
    EXPECT_TRUE(refuses(square(2, {1.0, 2.0, 2.0, 1.0})));
}

TEST(CholeskyTest, Singular)
{
    EXPECT_TRUE(refuses(square(2, {1.0, 1.0, 1.0, 1.0})));
    EXPECT_TRUE(refuses(square(3, {1.0, 2.0, -3.0, 2.0, 4.0, -6.0, -3.0, -6.0, 9.0})));
    EXPECT_TRUE(refuses(Block(5, 5)));
    EXPECT_TRUE(refuses(with_spectrum(std::vector<Real>{2.0, 0.0, 1.0, 3.0, 0.5}, 5)));
}

TEST(CholeskyTest, NotFinite)
{
    const Block a = definite(5, 1);
    for (const Real bad : {kNan, kInf, -kInf})
    {
        Block lower_entry = a;
        lower_entry.at(3, 1) = bad;
        EXPECT_TRUE(refuses(lower_entry));
        Block diagonal = a;
        diagonal.at(2, 2) = bad;
        EXPECT_TRUE(refuses(diagonal));
        Block upper = a;
        upper.at(1, 3) = bad;
        EXPECT_TRUE(same(factor_of(upper), factor_of(a)));
    }
}

TEST(CholeskyTest, Scaled)
{
    const Block a = definite(21, 2);
    for (const Real factor : {1e150, 1e-150})
    {
        const Block b = scaled(a, factor);
        EXPECT_EQ(backward_violations(b, factor_of(b)), 0);
    }
    EXPECT_TRUE(same(factor_of(scaled(a, kPower)), scaled(factor_of(a), kRoot)));
    EXPECT_TRUE(same(factor_of(scaled(a, 1.0 / kPower)), scaled(factor_of(a), 1.0 / kRoot)));
}

TEST(CholeskyTest, Overflow)
{
    EXPECT_TRUE(refuses(square(2, {1e-300, 1e308, 1e308, 1e308})));
    EXPECT_TRUE(refuses(square(3, {1e-300, 0.0, 1e308, 0.0, 1.0, 1.0, 1e308, 1.0, 1e308})));
}

TEST(CholeskyTest, Strided)
{
    const Block a = definite(5, 3);
    Block wide = filled(8, 7, kNan);
    Block out = filled(9, 6, -7.0);
    const Tile<Real> source = tile_of(wide).part(2, 1, {5, 5});
    for (Index j = 0; j < 5; ++j)
    {
        for (Index i = 0; i < 5; ++i)
        {
            source.at(i, j) = a.at(i, j);
        }
    }
    const Tile<Real> target = tile_of(out).part(3, 1, {5, 5});
    ASSERT_TRUE(cholesky(source, target));
    const Block lower = factor_of(a);
    for (Index j = 0; j < out.columns(); ++j)
    {
        for (Index i = 0; i < out.rows(); ++i)
        {
            const bool inside = i >= 3 && i < 8 && j >= 1 && j < 6;
            const Real expected = inside ? lower.at(i - 3, j - 1) : -7.0;
            EXPECT_EQ(std::bit_cast<std::uint64_t>(out.at(i, j)),
                      std::bit_cast<std::uint64_t>(expected));
        }
    }
}

TEST(CholeskyTest, Framed)
{
    Block expected(4, 3);
    std::ranges::copy(
        std::vector<Real>{-7.0, -7.0, -7.0, -7.0, -7.0, kNan, kNan, -7.0, -7.0, kNan, kNan, -7.0},
        expected.values().begin());
    for (const Real corner : {1.0, kInf})
    {
        const Block a = square(2, {1.0, 2.0, 2.0, corner});
        Block out = filled(4, 3, -7.0);
        EXPECT_FALSE(cholesky(tile_of(a), tile_of(out).part(1, 1, {2, 2})));
        EXPECT_TRUE(same(out, expected));
    }
}

TEST(CholeskyTest, Refused)
{
    Block wide(2, 3);
    Block lower = filled(2, 2, 3.0);
    EXPECT_EQ(refusal([&] { (void)cholesky(tile_of(wide), tile_of(lower)); }),
              "invalid argument: cholesky: matrix of 2 rows and 3 columns is not square");
    Block a = definite(3, 1);
    EXPECT_EQ(refusal([&] { (void)cholesky(tile_of(a), tile_of(lower)); }),
              "invalid argument: cholesky: factor of 2 rows and 2 columns for order 3");
    EXPECT_TRUE(same(lower, filled(2, 2, 3.0)));
    Block larger(4, 3);
    EXPECT_EQ(refusal([&] { (void)cholesky(tile_of(a), tile_of(larger)); }),
              "invalid argument: cholesky: factor of 4 rows and 3 columns for order 3");
}
