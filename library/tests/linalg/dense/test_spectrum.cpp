#include "linalg/dense/spectrum.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "draws.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "refusal.hpp"
#include "spectrum.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <type_traits>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kRoundoff;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::eigenvalues;
using biyos::linalg::Spectrum;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::test::all_missing;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::pivot;
using biyos::test::refusal;
using biyos::test::scaled;
using biyos::test::with_spectrum;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr Real kCluster = 0x1p-44;

template <typename T>
concept resizable = requires(T &spectrum) { spectrum.values.resize(1); } ||
                    requires(T &spectrum) { spectrum.values().resize(1); };

std::vector<Real> drawn(Index n, std::uint64_t seed)
{
    Engine engine(seed);
    std::vector<Real> values(to_size(n));
    for (Real &value : values)
    {
        value = pivot(engine) * dyadic(engine);
    }
    return values;
}

std::vector<Real> values_of(const Spectrum &spectrum)
{
    const std::span<const Real> values = spectrum.values();
    return {values.begin(), values.end()};
}

std::vector<Real> computed(const Block &a)
{
    Spectrum spectrum(a.rows());
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    return values_of(spectrum);
}

Real frobenius(std::span<const Real> values)
{
    Real sum = 0.0;
    for (const Real value : values)
    {
        sum += value * value;
    }
    return std::sqrt(sum);
}

Index misses(std::vector<Real> exact, std::span<const Real> values, Index roundings)
{
    if (exact.size() != values.size())
    {
        return to_index((std::max)(exact.size(), values.size()));
    }
    std::ranges::sort(exact);
    const Real n = static_cast<Real>(exact.size());
    const Real allowance = (n * n + roundings) * kRoundoff * frobenius(exact);
    Index count = 0;
    for (std::size_t k = 0; k < exact.size(); ++k)
    {
        count += std::abs(values[k] - exact[k]) > allowance ? 1 : 0;
    }
    return count;
}

Index misses(const std::vector<Real> &exact, std::uint64_t seed)
{
    return misses(exact, computed(with_spectrum(exact, seed)), 0);
}

std::vector<Real> scaled(std::vector<Real> values, Real factor)
{
    for (Real &value : values)
    {
        value *= factor;
    }
    return values;
}

}

TEST(SpectrumTest, Known)
{
    for (const Index n : {2, 3, 5, 21, 64, 85, 300})
    {
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            SCOPED_TRACE(n);
            EXPECT_EQ(misses(drawn(n, seed), seed), 0);
        }
    }
}

TEST(SpectrumTest, Ascending)
{
    const std::vector<Real> values = computed(with_spectrum(drawn(85, 4), 4));
    EXPECT_TRUE(std::ranges::is_sorted(values));
}

TEST(SpectrumTest, Empty)
{
    Spectrum spectrum(0);
    const Block a(0, 0);
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    EXPECT_TRUE(spectrum.values().empty());
}

TEST(SpectrumTest, Single)
{
    for (const Real value : {-2.5, 0.0, 3.0, std::numeric_limits<Real>::denorm_min(), 1e300})
    {
        Block a(1, 1);
        a.at(0, 0) = value;
        EXPECT_EQ(computed(a), std::vector<Real>{value});
    }
}

TEST(SpectrumTest, Repeated)
{
    EXPECT_EQ(misses({2.0, 2.0, 2.0, 2.0, -1.0, -1.0, -1.0, 0.0, 0.0, 5.0}, 1), 0);
    EXPECT_EQ(misses(std::vector<Real>(64, 3.0), 2), 0);
    EXPECT_EQ(misses(std::vector<Real>(85, 0.0), 3), 0);
}

TEST(SpectrumTest, Clustered)
{
    for (const Index n : {3, 21, 85})
    {
        std::vector<Real> values(to_size(n));
        for (std::size_t k = 0; k < values.size(); ++k)
        {
            values[k] = 1.0 + static_cast<Real>(k) * kCluster;
        }
        values.back() = -1.0;
        EXPECT_EQ(misses(values, 5), 0);
    }
}

TEST(SpectrumTest, Scaled)
{
    const std::vector<Real> values = drawn(21, 6);
    const Block a = with_spectrum(values, 6);
    for (const Real factor : {1e150, 1e-150})
    {
        const std::vector<Real> exact = scaled(values, factor);
        const Index roundings = 2;
        EXPECT_EQ(misses(exact, computed(scaled(a, factor)), roundings), 0);
    }
}

TEST(SpectrumTest, NotFinite)
{
    const Block a = with_spectrum(drawn(5, 7), 7);
    for (const Real bad : {kNan, kInf, -kInf})
    {
        Spectrum spectrum(5);
        Block lower = a;
        lower.at(4, 1) = bad;
        EXPECT_FALSE(eigenvalues(tile_of(lower), spectrum));
        EXPECT_TRUE(all_missing(spectrum.values()));
        Block diagonal = a;
        diagonal.at(0, 0) = bad;
        EXPECT_FALSE(eigenvalues(tile_of(diagonal), spectrum));
        EXPECT_TRUE(all_missing(spectrum.values()));
        Block upper = a;
        upper.at(1, 4) = bad;
        EXPECT_TRUE(eigenvalues(tile_of(upper), spectrum));
        EXPECT_EQ(values_of(spectrum), computed(a));
    }
}

TEST(SpectrumTest, Overflow)
{
    Spectrum spectrum(2);
    Block a(2, 2);
    std::ranges::fill(a.values(), 1e308);
    EXPECT_FALSE(eigenvalues(tile_of(a), spectrum));
    EXPECT_TRUE(all_missing(spectrum.values()));
    std::ranges::fill(a.values(), -1e308);
    EXPECT_FALSE(eigenvalues(tile_of(a), spectrum));
    EXPECT_TRUE(all_missing(spectrum.values()));
    std::ranges::fill(a.values(), 0x1p1022);
    EXPECT_EQ(misses({0.0, 0x1p1023}, computed(a), 0), 0);
}

TEST(SpectrumTest, Strided)
{
    const Block a = with_spectrum(drawn(5, 8), 8);
    Block wide(9, 8);
    std::ranges::fill(wide.values(), kNan);
    const Tile<Real> part = tile_of(wide).part(3, 2, {5, 5});
    for (Index j = 0; j < 5; ++j)
    {
        for (Index i = j; i < 5; ++i)
        {
            part.at(i, j) = a.at(i, j);
        }
    }
    Spectrum spectrum(5);
    EXPECT_TRUE(eigenvalues(part, spectrum));
    EXPECT_EQ(values_of(spectrum), computed(a));
}

TEST(SpectrumTest, Reused)
{
    const Block a = with_spectrum(drawn(21, 9), 9);
    const Block b = with_spectrum(drawn(21, 10), 10);
    Spectrum spectrum(21);
    const Real *values = spectrum.values().data();
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    EXPECT_TRUE(eigenvalues(tile_of(b), spectrum));
    EXPECT_EQ(values_of(spectrum), computed(b));
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    EXPECT_EQ(values_of(spectrum), computed(a));
    EXPECT_EQ(spectrum.values().data(), values);
}

TEST(SpectrumTest, Fixed)
{
    EXPECT_FALSE(resizable<Spectrum>);
    EXPECT_FALSE(std::is_move_constructible_v<Spectrum>);
    EXPECT_FALSE(std::is_move_assignable_v<Spectrum>);
}

TEST(SpectrumTest, Refused)
{
    const Block a = with_spectrum(drawn(3, 11), 11);
    Spectrum spectrum(3);
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    const Block wide(2, 3);
    EXPECT_EQ(refusal([&] { (void)eigenvalues(tile_of(wide), spectrum); }),
              "invalid argument: spectrum: matrix of 2 rows and 3 columns is not square");
    const Block smaller(2, 2);
    EXPECT_EQ(refusal([&] { (void)eigenvalues(tile_of(smaller), spectrum); }),
              "invalid argument: spectrum: matrix of order 2 against a spectrum of order 3");
    const Block larger(4, 4);
    EXPECT_EQ(refusal([&] { (void)eigenvalues(tile_of(larger), spectrum); }),
              "invalid argument: spectrum: matrix of order 4 against a spectrum of order 3");
    EXPECT_EQ(values_of(spectrum), computed(a));
    EXPECT_EQ(refusal([] { const Spectrum none(-1); }),
              "invalid argument: block: rows -1 is negative");
}
