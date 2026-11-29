#include "systems.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "spectrum.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::Matrix;
using biyos::linalg::Pattern;
using biyos::test::badly_scaled;
using biyos::test::eigenvalues;
using biyos::test::indefinite;
using biyos::test::Inertia;
using biyos::test::inertia_of;
using biyos::test::kMild;
using biyos::test::kSpread;
using biyos::test::largest;
using biyos::test::quasidefinite;
using biyos::test::singular;
using biyos::test::Sizes;
using biyos::test::System;

constexpr Sizes kSizes{.primal = 30, .dual = 12, .links = 3};
constexpr std::uint64_t kSeeds = 6;
constexpr Index kCopies = 4;
constexpr Real kLowerBound = 1.0 - 0x1p-30;
constexpr Real kZeroBound = 0x1p-40;
constexpr Real kNonzeroBound = 0x1p-20;

bool same(const Matrix &a, const Matrix &b)
{
    return std::ranges::equal(a.pattern().starts(), b.pattern().starts()) &&
           std::ranges::equal(a.pattern().rows(), b.pattern().rows()) &&
           std::ranges::equal(a.values(), b.values(), biyos::identical);
}

Real smallest(std::span<const Real> values)
{
    Real least = INFINITY;
    for (const Real value : values)
    {
        least = (std::min)(least, std::abs(value));
    }
    return least;
}

std::vector<Real> diagonal(const Matrix &matrix)
{
    const Pattern &pattern = matrix.pattern();
    std::vector<Real> values;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        values.push_back(matrix.values()[biyos::to_size(pattern.starts()[biyos::to_size(j)])]);
    }
    return values;
}

bool is_zero(Real value)
{
    return std::fpclassify(value) == FP_ZERO;
}

Index zeros(std::span<const Real> values)
{
    return static_cast<Index>(std::ranges::count_if(values, is_zero));
}

Index touches(const Block &dense, Index column)
{
    Index count = 0;
    for (Index row = 0; row < dense.rows(); ++row)
    {
        const bool dual = is_zero(dense.at(row, row));
        count += dual && !is_zero(dense.at(row, column)) ? 1 : 0;
    }
    return count;
}

bool owns_pivot(const Block &dense, Index row)
{
    for (Index column = 0; column < dense.columns(); ++column)
    {
        const bool primal = !is_zero(dense.at(column, column));
        if (primal && !is_zero(dense.at(row, column)) && touches(dense, column) == 1)
        {
            return true;
        }
    }
    return false;
}

void expect_dense(const System &system)
{
    const Pattern &pattern = system.matrix.pattern();
    const Block &dense = system.dense;
    ASSERT_EQ(dense.rows(), pattern.size());
    ASSERT_EQ(dense.columns(), pattern.size());
    Index held = 0;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (Index i = 0; i < pattern.size(); ++i)
        {
            EXPECT_TRUE(biyos::identical(dense.at(i, j), dense.at(j, i)));
            held += is_zero(dense.at(i, j)) ? 0 : 1;
        }
    }
    const Index stored = static_cast<Index>(2 * pattern.entries()) - pattern.size();
    EXPECT_LE(held, stored);
}

void expect_inertia(const System &system)
{
    const std::vector<Real> values = eigenvalues(system.dense);
    EXPECT_EQ(inertia_of(values), system.inertia);
    const Real scale = largest(values);
    for (const Real value : values)
    {
        const Real size = std::abs(value);
        EXPECT_TRUE(size <= kZeroBound * scale || size >= kNonzeroBound * scale) << value;
    }
}

}

TEST(SystemTest, Quasidefinite)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = quasidefinite(seed, kSizes);
        EXPECT_EQ(system.inertia, (Inertia{.positive = 30, .negative = 12, .zero = 0}));
        expect_dense(system);
        expect_inertia(system);
        EXPECT_GE(smallest(eigenvalues(system.dense)), kLowerBound);
    }
}

TEST(SystemTest, Indefinite)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, kSizes);
        EXPECT_EQ(system.inertia, (Inertia{.positive = 30, .negative = 12, .zero = 0}));
        EXPECT_EQ(zeros(diagonal(system.matrix)), kSizes.dual);
        expect_dense(system);
        expect_inertia(system);
    }
}

TEST(SystemTest, Singular)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = singular(seed, kSizes, kCopies);
        EXPECT_EQ(system.inertia, (Inertia{.positive = 30, .negative = 8, .zero = kCopies}));
        EXPECT_EQ(zeros(diagonal(system.matrix)), kSizes.dual);
        expect_dense(system);
        expect_inertia(system);
    }
}

TEST(SystemTest, Square)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, {.primal = 8, .dual = 8, .links = 2});
        EXPECT_EQ(system.inertia, (Inertia{.positive = 8, .negative = 8, .zero = 0}));
        expect_inertia(system);
        const System lost = singular(seed, {.primal = 6, .dual = 8, .links = 2}, 2);
        EXPECT_EQ(lost.inertia, (Inertia{.positive = 6, .negative = 6, .zero = 2}));
        expect_inertia(lost);
    }
}

TEST(SystemTest, Pivots)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, {.primal = 6, .dual = 5, .links = 3});
        const Block &dense = system.dense;
        for (Index row = 0; row < dense.rows(); ++row)
        {
            EXPECT_TRUE(!is_zero(dense.at(row, row)) || owns_pivot(dense, row)) << row;
        }
    }
}

TEST(SystemTest, Scaled)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = quasidefinite(seed, kSizes);
        const System scaled = badly_scaled(system, seed, kSpread);
        EXPECT_EQ(scaled.inertia, system.inertia);
        EXPECT_TRUE(
            std::ranges::equal(scaled.matrix.pattern().rows(), system.matrix.pattern().rows()));
        const std::span<const Real> before = system.matrix.values();
        const std::span<const Real> after = scaled.matrix.values();
        for (std::size_t k = 0; k < before.size(); ++k)
        {
            int was = 0;
            int now = 0;
            EXPECT_TRUE(biyos::identical(std::frexp(before[k], &was), std::frexp(after[k], &now)));
            EXPECT_LE(std::abs(now - was), 2 * kSpread);
        }
        const std::vector<Real> diagonals = diagonal(scaled.matrix);
        EXPECT_GE(largest(diagonals) / smallest(diagonals), std::ldexp(1.0, 2 * kSpread));
        expect_dense(scaled);
        expect_inertia(badly_scaled(system, seed, kMild));
    }
}

TEST(SystemTest, Seeded)
{
    EXPECT_TRUE(same(quasidefinite(7, kSizes).matrix, quasidefinite(7, kSizes).matrix));
    EXPECT_TRUE(same(indefinite(7, kSizes).matrix, indefinite(7, kSizes).matrix));
    EXPECT_TRUE(same(singular(7, kSizes, kCopies).matrix, singular(7, kSizes, kCopies).matrix));
    const System system = indefinite(7, kSizes);
    EXPECT_TRUE(
        same(badly_scaled(system, 3, kSpread).matrix, badly_scaled(system, 3, kSpread).matrix));
    EXPECT_FALSE(same(quasidefinite(7, kSizes).matrix, quasidefinite(8, kSizes).matrix));
    EXPECT_FALSE(same(indefinite(7, kSizes).matrix, indefinite(8, kSizes).matrix));
    EXPECT_FALSE(same(singular(7, kSizes, kCopies).matrix, singular(8, kSizes, kCopies).matrix));
    EXPECT_FALSE(
        same(badly_scaled(system, 3, kSpread).matrix, badly_scaled(system, 4, kSpread).matrix));
}

TEST(SystemTest, Small)
{
    const Sizes none{.primal = 0, .dual = 0, .links = 2};
    EXPECT_EQ(indefinite(1, none).matrix.pattern().size(), 0);
    EXPECT_EQ(badly_scaled(quasidefinite(1, none), 1, kSpread).matrix.pattern().size(), 0);
    const Sizes pair{.primal = 1, .dual = 1, .links = 2};
    expect_inertia(indefinite(1, pair));
    expect_inertia(singular(1, {.primal = 1, .dual = 2, .links = 2}, 1));
    expect_inertia(badly_scaled(quasidefinite(1, pair), 1, kMild));
}

TEST(SystemTest, Sizes)
{
    EXPECT_THROW(indefinite(1, {.primal = 2, .dual = 3, .links = 1}), std::invalid_argument);
    EXPECT_THROW(quasidefinite(1, {.primal = -1, .dual = 0, .links = 1}), std::invalid_argument);
    EXPECT_THROW(indefinite(1, {.primal = 2, .dual = 1, .links = -1}), std::invalid_argument);
    EXPECT_THROW(quasidefinite(1, {.primal = 2, .dual = -1, .links = 1}), std::invalid_argument);
    EXPECT_THROW(singular(1, kSizes, -1), std::invalid_argument);
    EXPECT_THROW(singular(1, kSizes, kSizes.dual), std::invalid_argument);
    EXPECT_NO_THROW(singular(1, {.primal = 2, .dual = 4, .links = 1}, 2));
}
