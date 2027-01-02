#include "linalg/climb/drift.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "entries.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::Real;
using biyos::to_size;
using biyos::linalg::Drift;
using biyos::linalg::Matrix;
using biyos::linalg::Symmetric;
using biyos::linalg::Tile;
using biyos::test::assemble;

constexpr Index kSize = 4000;
constexpr Real kDiagonal = 4.0;
constexpr Real kScale = 0.5;
constexpr Real kError = 1e-6;
constexpr int kSeed = 3;

Matrix diagonal(Index size, Real last = kDiagonal)
{
    std::vector<biyos::test::Entry> entries;
    for (Index j = 0; j < size; ++j)
    {
        entries.push_back({j, j, j + 1 < size ? kDiagonal : last});
    }
    return assemble(size, entries);
}

std::vector<Real> posed(Index size, int seed)
{
    Drift drift;
    drift.prepare(size, seed);
    const std::vector<Real> scale(to_size(size), kScale);
    const Matrix a = diagonal(size);
    const std::span<const Real> side = drift.pose(Symmetric(a), scale).column(0);
    return {side.begin(), side.end()};
}

Real drift_of(Real pivot)
{
    Drift drift;
    drift.prepare(kSize, kSeed);
    const Matrix a = diagonal(kSize);
    const std::vector<Real> scale(to_size(kSize), kScale);
    const Tile<Real> trial = drift.pose(Symmetric(a), scale);
    for (Real &value : trial.column(0))
    {
        value /= pivot;
    }
    drift.observe(scale);
    return drift.norm();
}

TEST(DriftTest, Exact)
{
    EXPECT_EQ(drift_of(kDiagonal), 0.0);
}

TEST(DriftTest, Frobenius)
{
    const Real error = 0.5;
    const Real norm = error * std::sqrt(Real(kSize));
    EXPECT_NEAR(drift_of(kDiagonal / (1.0 + error)), norm, 0.05 * norm);
}

Real strain_of(Real last)
{
    Drift drift;
    drift.prepare(kSize, kSeed);
    const Matrix a = diagonal(kSize, last);
    const std::vector<Real> scale(to_size(kSize), kScale);
    for (const bool again : {false, true})
    {
        const Tile<Real> trial =
            again ? drift.repose(Symmetric(a), scale) : drift.pose(Symmetric(a), scale);
        for (Real &value : trial.column(0))
        {
            value /= kDiagonal * (1.0 + kError);
        }
        trial.at(kSize - 1, 0) = 0.0;
        drift.observe(scale);
    }
    return drift.strain(Symmetric(a), scale, kScale * kScale * kDiagonal);
}

TEST(DriftTest, Strain)
{
    EXPECT_LT(strain_of(0.0), 1e2 * kError * kError);
    EXPECT_NEAR(strain_of(0.5 * kDiagonal), 0.5, 1e-3);
}

TEST(DriftTest, Redrawn)
{
    Drift drift;
    drift.prepare(kSize, kSeed);
    const Matrix a = diagonal(kSize);
    const std::vector<Real> scale(to_size(kSize), kScale);
    const std::span<const Real> side = drift.pose(Symmetric(a), scale).column(0);
    const std::vector<Real> first(side.begin(), side.end());
    drift.pose(Symmetric(a), scale);
    Real product = 0.0;
    for (std::size_t i = 0; i < first.size(); ++i)
    {
        product += first[i] * side[i];
    }
    const Real squares = Real(kSize) * std::pow(kDiagonal * kScale, 2);
    EXPECT_LT(std::abs(product), 0.1 * squares);
}

TEST(DriftTest, Spread)
{
    const std::vector<Real> side = posed(kSize, kSeed);
    const Real largest = kDiagonal * kScale * std::sqrt(3.0);
    const auto [low, high] = std::ranges::minmax(side);
    EXPECT_GE(low, -largest);
    EXPECT_LE(high, largest);
    EXPECT_LT(low, -0.9 * largest);
    EXPECT_GT(high, 0.9 * largest);
}

TEST(DriftTest, Seeded)
{
    EXPECT_TRUE(std::ranges::equal(posed(kSize, 0), posed(kSize, 0), identical));
    EXPECT_FALSE(std::ranges::equal(posed(kSize, 0), posed(kSize, 1), identical));
}

}
