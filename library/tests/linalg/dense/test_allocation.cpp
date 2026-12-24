#include "allocations.hpp"
#include "core/numbers.hpp"
#include "linalg/dense/cholesky.hpp"
#include "linalg/dense/spectrum.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <gtest/gtest.h>

#include <cstddef>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::linalg::Block;
using biyos::linalg::cholesky;
using biyos::linalg::eigenvalues;
using biyos::linalg::Spectrum;
using biyos::linalg::spectrum_for;
using biyos::linalg::tile_of;
using biyos::test::allocations;

constexpr Index kOrder = 85;

Block definite()
{
    Block a(kOrder, kOrder);
    for (Index j = 0; j < kOrder; ++j)
    {
        for (Index i = 0; i < kOrder; ++i)
        {
            a.at(i, j) = (i == j ? kOrder : 0.0) + 1.0 / static_cast<Real>(1 + i + j);
        }
    }
    return a;
}

}

TEST(AllocationTest, Cholesky)
{
    const Block a = definite();
    Block lower(kOrder, kOrder);
    const std::size_t first = allocations();
    EXPECT_TRUE(cholesky(tile_of(a), tile_of(lower)));
    EXPECT_EQ(allocations(), first);
}

TEST(AllocationTest, Spectrum)
{
    const Block a = definite();
    Spectrum spectrum = spectrum_for(kOrder);
    const std::size_t first = allocations();
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    EXPECT_TRUE(eigenvalues(tile_of(a), spectrum));
    EXPECT_EQ(allocations(), first);
}
