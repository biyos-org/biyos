#include "allocations.hpp"
#include "core/numbers.hpp"
#include "mixed.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::solver::search::Explorer;
using biyos::solver::search::Proofs;
using biyos::solver::search::proofs_of;
using biyos::test::allocated_bytes;
using biyos::test::allocations;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::Mixed;
using biyos::test::PendingFailure;
using biyos::test::Rig;
using biyos::tree::Box;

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
    return proofs_of(rig.model, rig.env.registry(), rig.lookup, rig.timing, rig.deadline);
}

Proofs interrupted(Rig &rig, std::size_t successes)
{
    const PendingFailure failure(successes);
    return proofs(rig);
}

constexpr biyos::tree::Node kRoot{.id = 0,
                                  .bound = -biyos::kInfinity,
                                  .proven = -biyos::kInfinity,
                                  .estimate = -biyos::kInfinity,
                                  .parent = 0,
                                  .depth = 0,
                                  .start = 0,
                                  .count = 0,
                                  .live = 0,
                                  .state = biyos::tree::State::Open};

Box pinned(const Rig &rig, const Box &box, std::span<const Real> point)
{
    std::vector<Real> lower(box.lower().begin(), box.lower().end());
    std::vector<Real> upper(box.upper().begin(), box.upper().end());
    for (Index j = 0; j < rig.model.n_variables(); ++j)
    {
        if (rig.model.variable(j).kind != biyos::VariableKind::Continuous)
        {
            const std::size_t column = static_cast<std::size_t>(j);
            lower[column] = std::round(point[column]);
            upper[column] = lower[column];
        }
    }
    return {lower, upper};
}

std::size_t node_solves(Rig &rig, const Box &box, const Box &pins)
{
    const std::size_t before = allocations();
    static_cast<void>(rig.node.solve(box, rig.deadline, rig.timing));
    static_cast<void>(rig.node.round());
    static_cast<void>(rig.node.fix(pins.lower(), pins.upper(), rig.deadline, rig.timing));
    static_cast<void>(rig.node.round());
    return allocations() - before;
}

std::size_t evaluation(Explorer &explorer, const Box &box)
{
    const std::size_t before = allocations();
    static_cast<void>(explorer.evaluate(kRoot, box, biyos::kInfinity));
    return allocations() - before;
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

TEST(AllocationTest, Explorer)
{
    Rig rig(built(sized(4)));
    Explorer explorer(rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing);
    const Box box = rig.node.box().value();
    const biyos::solver::search::NodeResult solved = rig.node.solve(box, rig.deadline, rig.timing);
    ASSERT_TRUE(solved.point);
    const Box pins = pinned(rig, box, *solved.point);
    static_cast<void>(node_solves(rig, box, pins));
    const std::size_t solves = node_solves(rig, box, pins);
    EXPECT_EQ(evaluation(explorer, box), solves);
}
