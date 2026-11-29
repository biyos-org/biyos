#include "harness.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/sparse/block.hpp"
#include "systems.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr std::uint64_t kSeeds = 6;

constexpr Sizes kShapes[] = {
    {.primal = 6, .dual = 4, .links = 2},
    {.primal = 3, .dual = 3, .links = 1},
    {.primal = 9, .dual = 2, .links = 3},
};

}

std::vector<System> quasidefinite_systems()
{
    std::vector<System> all;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const Sizes &sizes : kShapes)
        {
            all.push_back(quasidefinite(seed, sizes));
        }
    }
    return all;
}

std::vector<System> mixed_systems()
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

SignList signs_of(const linalg::Block &front, Index summed)
{
    SignList signs;
    for (Index k = 0; k < summed; ++k)
    {
        signs.push_back(std::signbit(front.at(k, k)) ? kMinus : kPlus);
    }
    return signs;
}

void expect_identity(std::span<const Index> permutation)
{
    for (std::size_t i = 0; i < permutation.size(); ++i)
    {
        EXPECT_EQ(permutation[i], static_cast<Index>(i));
    }
}

void expect_rebuilt(const Tolerances &tolerances,
                    const linalg::Block &have,
                    const linalg::Block &want)
{
    for (Index j = 0; j < want.columns(); ++j)
    {
        for (Index i = j; i < want.rows(); ++i)
        {
            EXPECT_TRUE(tolerances.approx_equal(have.at(i, j), want.at(i, j)))
                << i << ", " << j << ": " << have.at(i, j) << " against " << want.at(i, j);
        }
    }
}

}
