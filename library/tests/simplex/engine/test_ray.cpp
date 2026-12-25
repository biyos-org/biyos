#include "core/numbers.hpp"
#include "programs.hpp"
#include "runner.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Real;
using biyos::simplex::Ending;
using biyos::simplex::Outcome;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::certifies;
using biyos::test::exactly;
using biyos::test::expect_optimal;
using biyos::test::kAllowance;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Runner;

Program above(Real bound)
{
    return {
        .variables = {{.cost = 1.0, .range = {.lower = 0.0, .upper = 1.0}, .column = {{0, 1.0}}}},
        .rows = {{.range = at_least(bound)}}};
}

Program leaning(Real tilt, Real gap)
{
    return {
        .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0 - tilt}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}, {1, 1.0}}}},
        .rows = {{.range = at_least(1.0 + gap)}, {.range = at_most(1.0)}},
    };
}

}

TEST(EngineTest, Farkas)
{
    Program program{
        .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}},
                      {.cost = 2.0, .range = kPositive, .column = {{0, 2.0}, {1, 1.0}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}, {2, 1.0}}},
                      {.cost = 1.0, .range = {.lower = 0.0, .upper = 0.25}, .column = {{0, 1.0}}}},
        .rows = {{.range = at_least(4.0)},
                 {.range = at_most(1.0)},
                 {.range = exactly(1.0), .constant = 0.5}},
    };
    const Outcome infeasible = Runner().solve(program);
    ASSERT_EQ(infeasible.ending, Ending::Infeasible);
    EXPECT_TRUE(certifies(program, infeasible.ray));
    program.rows[1].range = at_most(2.0);
    const Outcome feasible = Runner().solve(program);
    expect_optimal(program, feasible);
    EXPECT_TRUE(feasible.ray.empty());
}

TEST(EngineTest, Allowed)
{
    const Program inside = above(1.0 + 0.5 * kAllowance);
    expect_optimal(inside, Runner().solve(inside));
    const Program between = above(1.0 + 1.5 * kAllowance);
    EXPECT_EQ(Runner().solve(between).ending, Ending::Undecided);
    const Program outside = above(1.0 + 3.0 * kAllowance);
    const Outcome outcome = Runner().solve(outside);
    ASSERT_EQ(outcome.ending, Ending::Infeasible);
    EXPECT_TRUE(certifies(outside, outcome.ray));
}

TEST(EngineTest, Tiny)
{
    Program program = above(2.0);
    program.rows.push_back({.range = kUnbounded});
    program.variables.push_back(
        {.cost = 1.0, .range = kPositive, .column = {{0, 1e-15}, {1, 1.0}}});
    const Outcome open = Runner().solve(program);
    EXPECT_EQ(open.ending, Ending::Undecided);
    EXPECT_TRUE(open.ray.empty());
    EXPECT_EQ(open.record.kept, 1);
    program.variables[1].range.upper = 1.0;
    const Outcome closed = Runner().solve(program);
    ASSERT_EQ(closed.ending, Ending::Infeasible);
    EXPECT_TRUE(certifies(program, closed.ray));
}

TEST(EngineTest, Farther)
{
    const Program program{
        .variables = {{.cost = 1.0,
                       .range = {.lower = 0.0, .upper = 1e12},
                       .column = {{0, 1.0}, {1, 0x1p-53}, {2, 1.0}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}, {2, 1.0}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{0, -1.0}, {1, 1.0}}}},
        .rows = {{.range = at_least(1.0 + 1e-5)}, {.range = exactly(0.0)}, {.range = at_most(1.0)}},
    };
    EXPECT_EQ(Runner().solve(program).ending, Ending::Undecided);
}

TEST(EngineTest, Leaning)
{
    const Program far = leaning(0x1p-50, 1.0);
    EXPECT_EQ(Runner().solve(far).ending, Ending::Undecided);
    Program near = leaning(0x1p-48, 0x1p-47);
    near.allowance = 0.0;
    EXPECT_EQ(Runner().solve(near).ending, Ending::Undecided);
}
