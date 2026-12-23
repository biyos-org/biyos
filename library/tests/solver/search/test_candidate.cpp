#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/timing/timer.hpp"
#include "mixed.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "solver/search/node.hpp"
#include "timed.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace
{

using biyos::identical;
using biyos::Real;
using biyos::TimingTree;
using biyos::solver::search::Explorer;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::continuous;
using biyos::test::integer;
using biyos::test::Mixed;
using biyos::test::Rig;
using biyos::test::under;
using biyos::tree::Evaluation;
using biyos::tree::Node;

constexpr Real kDrift = 8e-6;
constexpr Real kCrossed = 2.000005;

constexpr Node kRoot{.id = 0,
                     .bound = -biyos::kInfinity,
                     .proven = -biyos::kInfinity,
                     .estimate = -biyos::kInfinity,
                     .parent = -1,
                     .depth = 0,
                     .start = 0,
                     .count = 0,
                     .live = 0,
                     .state = biyos::tree::State::Open};
constexpr Node kChild{.id = 1,
                      .bound = -biyos::kInfinity,
                      .proven = -biyos::kInfinity,
                      .estimate = -biyos::kInfinity,
                      .parent = 0,
                      .depth = 1,
                      .start = 0,
                      .count = 0,
                      .live = 0,
                      .state = biyos::tree::State::Open};
constexpr std::array kNodes{kRoot, kChild};

Mixed near()
{
    return {
        .columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
        .linear = {-2.0 * (1.0 + kDrift), -4.6},
        .squares = {1.0, 1.0},
        .rows = {{.linear = {1.0, 1.0}, .squares = {}, .lower = -biyos::kInfinity, .upper = 5.0}},
        .sense = biyos::ObjectiveSense::Minimize};
}

Mixed edge()
{
    const Mixed::Row cap{.linear = {1.0, -1.0},
                         .squares = {},
                         .lower = -biyos::kInfinity,
                         .upper = kDrift};
    const Mixed::Row floor{.linear = {1.0, 1.0},
                           .squares = {},
                           .lower = 2.0 + kDrift,
                           .upper = biyos::kInfinity};
    return {.columns = {integer(0.0, 4.0), continuous(0.0, 4.0)},
            .linear = {-1.0, 2.0},
            .squares = {},
            .rows = {cap, floor},
            .sense = biyos::ObjectiveSense::Minimize};
}

Mixed stuck()
{
    Mixed mixed = edge();
    mixed.columns[1] = continuous(0.0, 1.0 + kDrift / 2.0);
    return mixed;
}

Mixed crossing()
{
    Mixed mixed = near();
    mixed.columns[0] = integer(kCrossed, 5.0);
    mixed.linear[0] = -2.0;
    return mixed;
}

Explorer explorer_of(Rig &rig)
{
    return {rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing};
}

Evaluation evaluated(Rig &rig, Explorer &explorer, const Node &node)
{
    const biyos::tree::Box box = rig.node.box().value();
    return explorer.evaluate(node, box, biyos::kInfinity);
}

std::int64_t count_of(const TimingTree &tree, std::string_view name, std::string_view parent)
{
    std::int64_t count = 0;
    for (std::size_t at = 0; at < tree.nodes().size(); ++at)
    {
        const TimingTree::Node &timed = tree.nodes()[at];
        if (timed.name == name && (parent.empty() || under(tree, at, parent)))
        {
            count += timed.count;
        }
    }
    return count;
}

}

TEST(CandidateTest, Rounded)
{
    Rig rig(built(near()));
    Explorer explorer = explorer_of(rig);
    const Evaluation evaluation = evaluated(rig, explorer, kChild);
    ASSERT_TRUE(evaluation.candidate);
    explorer.accept(kChild);
    const std::span<const Real> x = explorer.incumbent();
    ASSERT_EQ(x.size(), 2U);
    EXPECT_TRUE(identical(x[0], 1.0));
    EXPECT_TRUE(identical(evaluation.candidate->objective, rig.problem.objective(x)));
    EXPECT_EQ(count_of(rig.tree, "node", "round"), 0);
}

TEST(CandidateTest, Crossing)
{
    for (const Node &node : kNodes)
    {
        SCOPED_TRACE(node.depth);
        Rig rig(built(crossing()));
        Explorer explorer = explorer_of(rig);
        const Evaluation evaluation = evaluated(rig, explorer, node);
        ASSERT_TRUE(evaluation.candidate);
        explorer.accept(node);
        const std::span<const Real> x = explorer.incumbent();
        ASSERT_EQ(x.size(), 2U);
        EXPECT_TRUE(identical(x[0], 3.0));
    }
}

TEST(CandidateTest, Kept)
{
    for (const Mixed &mixed : {bowl(), near(), edge(), stuck()})
    {
        for (const Node &node : kNodes)
        {
            SCOPED_TRACE(node.depth);
            Rig plain(built(mixed));
            const biyos::tree::Box box = plain.node.box().value();
            const Evaluation solved = plain.solve(box.lower(), box.upper()).evaluation;
            Rig rig(built(mixed));
            Explorer explorer = explorer_of(rig);
            const Evaluation evaluation = evaluated(rig, explorer, node);
            EXPECT_EQ(evaluation.outcome, solved.outcome);
            EXPECT_EQ(evaluation.proved, solved.proved);
            EXPECT_TRUE(identical(evaluation.bound, solved.bound));
        }
    }
}
