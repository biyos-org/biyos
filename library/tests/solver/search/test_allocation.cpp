#include "allocations.hpp"
#include "core/numbers.hpp"
#include "mixed.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "rig.hpp"
#include "solver/search/node.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::solver::search::Proofs;
using biyos::solver::search::proofs_of;
using biyos::test::allocated_bytes;
using biyos::test::allocations;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::Mixed;
using biyos::test::PendingFailure;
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

Proofs proofs(Rig &rig)
{
    return proofs_of(rig.model, rig.env.registry(), rig.lookup, rig.timing);
}

Proofs interrupted(Rig &rig, std::size_t successes)
{
    const PendingFailure failure(successes);
    return proofs(rig);
}

void expect_unproved(const Proofs &found, std::size_t rows)
{
    EXPECT_FALSE(found.objective);
    ASSERT_EQ(found.rows.size(), rows);
    for (const biyos::relax::Sides &sides : found.rows)
    {
        EXPECT_FALSE(sides.lower);
        EXPECT_FALSE(sides.upper);
    }
}

}

TEST(AllocationTest, Proofs)
{
    Rig rig(built(bowl()));
    const std::size_t before = allocations();
    const Proofs whole = proofs(rig);
    const std::size_t count = allocations() - before;
    ASSERT_TRUE(whole.objective);
    ASSERT_GT(count, 0U);
    for (std::size_t successes = 0; successes < count; ++successes)
    {
        SCOPED_TRACE(successes);
        expect_unproved(interrupted(rig, successes), whole.rows.size());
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
