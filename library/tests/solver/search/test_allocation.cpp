#include "allocations.hpp"
#include "core/numbers.hpp"
#include "mixed.hpp"
#include "models.hpp"
#include "rig.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::test::allocated_bytes;
using biyos::test::built;
using biyos::test::Mixed;
using biyos::test::Rig;

constexpr Real kTop = 4.0;

Mixed sized(Index columns)
{
    Mixed mixed;
    std::vector<Real> ones;
    for (Index j = 0; j < columns; ++j)
    {
        const bool whole = j % 2 == 0;
        mixed.columns.push_back(whole ? biyos::test::integer(0.0, kTop)
                                      : biyos::test::continuous(0.0, kTop));
        mixed.linear.push_back(-1.5 - static_cast<Real>(j % 3));
        mixed.squares.push_back(1.0);
        ones.push_back(1.0);
    }
    const Real total = static_cast<Real>(columns);
    mixed.rows.push_back(
        {.linear = ones, .squares = {}, .lower = -biyos::kInfinity, .upper = total});
    return mixed;
}

std::size_t node_bytes(Index columns)
{
    Rig rig(built(sized(columns)));
    const std::vector<Real> lower(static_cast<std::size_t>(columns), 0.0);
    const std::vector<Real> upper(static_cast<std::size_t>(columns), kTop);
    rig.solve(lower, upper);
    const std::size_t before = allocated_bytes();
    rig.solve(lower, upper);
    return allocated_bytes() - before;
}

}

TEST(AllocationTest, NodeBytes)
{
    const std::size_t small = node_bytes(4);
    const std::size_t large = node_bytes(16);
    EXPECT_GT(small, 0U);
    EXPECT_GT(large, small);
    testing::Test::RecordProperty("small", std::to_string(small));
    testing::Test::RecordProperty("large", std::to_string(large));
}
