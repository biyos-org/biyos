#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "programs.hpp"
#include "runner.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::basis::Status;
using biyos::simplex::Basis;
using biyos::simplex::Ending;
using biyos::simplex::Outcome;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::certifies;
using biyos::test::exactly;
using biyos::test::expect_optimal;
using biyos::test::form_of;
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::residual_of;
using biyos::test::Runner;

const Program kBoxes{
    .variables = {{.cost = -1.0, .range = {.lower = 0.0, .upper = 4.0}, .column = {{0, 1.0}}},
                  {.cost = -3.0, .range = {.lower = 0.0, .upper = 2.0}, .column = {{0, 1.0}}},
                  {.cost = 1.0, .range = kPositive, .column = {{0, 2.0}}}},
    .rows = {{.range = at_most(5.0)}},
};

struct Chain
{
    Real link;
    Real past;
};

const Basis kChained(
    3,
    {Status::Basic, Status::Basic, Status::Basic, Status::Lower, Status::Lower, Status::Lower});

Program chained(const Chain &chain)
{
    const Real second = 0.5 + chain.link * (1.0 + chain.past);
    return {
        .variables = {{.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}, {1, 1.0}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{1, -chain.link}, {2, 1.0}}},
                      {.cost = -1.0, .range = at_most(1.0), .column = {{2, -chain.link}}}},
        .rows = {{.range = exactly(1.0)},
                 {.range = exactly(1.0 - chain.link * second)},
                 {.range = exactly(0.5)}},
    };
}

}

TEST(EngineTest, Boxes)
{
    const Outcome outcome = Runner().solve(kBoxes);
    expect_optimal(kBoxes, outcome);
    EXPECT_EQ(outcome.record.opening, 0);
    EXPECT_NEAR(residual_of(kBoxes, outcome.point).objective, -9.0, 1e-5);
}

TEST(EngineTest, Flipped)
{
    const Program program{
        .variables = {{.cost = 1.0, .range = {.lower = 0.0, .upper = 2.0}, .column = {{0, 1.0}}},
                      {.cost = -1.0, .range = {.lower = 0.0, .upper = 3.0}, .column = {{0, -2.0}}},
                      {.cost = 3.0, .range = kPositive, .column = {{0, 1.0}}}},
        .rows = {{.range = at_least(10.0)}},
    };
    const Outcome outcome = Runner().solve(program);
    expect_optimal(program, outcome);
    EXPECT_EQ(outcome.point.x, std::vector<Real>({2.0, 0.0, 8.0, 10.0}));
    EXPECT_EQ(outcome.record.flips, 2);
    EXPECT_EQ(outcome.record.iterations, 1);
}

TEST(EngineTest, Unconstrained)
{
    const Program program{
        .variables = {{.cost = 1.0, .range = at_least(2.0), .column = {}},
                      {.cost = -1.0, .range = {.lower = 0.0, .upper = 3.0}, .column = {}},
                      {.cost = 0.0, .range = kUnbounded, .column = {}}},
        .rows = {},
    };
    const Outcome outcome = Runner().solve(program);
    expect_optimal(program, outcome);
    EXPECT_NEAR(residual_of(program, outcome.point).objective, -1.0, 1e-12);
}

TEST(EngineTest, Columnless)
{
    const Program inside{.variables = {}, .rows = {{.range = at_least(1.0), .constant = 2.0}}};
    expect_optimal(inside, Runner().solve(inside));
    const Program outside{.variables = {}, .rows = {{.range = at_least(3.0), .constant = 2.0}}};
    const Outcome outcome = Runner().solve(outside);
    ASSERT_EQ(outcome.ending, Ending::Infeasible);
    EXPECT_TRUE(certifies(outside, outcome.ray));
}

TEST(EngineTest, Bare)
{
    const Program program{.variables = {}, .rows = {}, .constant = 4.0};
    const Outcome outcome = Runner().solve(program);
    expect_optimal(program, outcome);
    EXPECT_EQ(outcome.record.iterations, 0);
}

TEST(EngineTest, EmptyRow)
{
    Program program = kBoxes;
    program.rows.push_back({.range = at_most(-1.0), .constant = 0.0});
    const Outcome outcome = Runner().solve(program);
    ASSERT_EQ(outcome.ending, Ending::Infeasible);
    EXPECT_TRUE(certifies(program, outcome.ray));
}

TEST(EngineTest, Singular)
{
    const Program program{
        .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}, {1, 2.0}}},
                      {.cost = 1.0, .range = kPositive, .column = {{0, 2.0}, {1, 4.0}}}},
        .rows = {{.range = at_least(1.0)}, {.range = at_least(1.0)}},
    };
    const Basis basis(2, {Status::Basic, Status::Basic, Status::Lower, Status::Lower});
    const Outcome outcome = Runner().solve(form_of(program), basis);
    expect_optimal(program, outcome);
    EXPECT_EQ(outcome.record.repairs, 1);
    EXPECT_NEAR(residual_of(program, outcome.point).objective, 0.5, 1e-5);
}

TEST(EngineTest, Doubted)
{
    for (const Chain chain :
         {Chain{.link = 0x1p-20, .past = 0x1p-9}, Chain{.link = 0x1p-24, .past = 0x1p-4}})
    {
        const Outcome outcome = Runner().solve(form_of(chained(chain)), kChained);
        EXPECT_EQ(outcome.ending, Ending::Undecided);
        EXPECT_EQ(outcome.primal.count, 1);
        EXPECT_NEAR(outcome.primal.sum, chain.past, 1e-5);
    }
}

TEST(EngineTest, Masked)
{
    const Program program = chained({.link = 1e-7, .past = 0x1p-4});
    const Outcome outcome = Runner().solve(form_of(program), kChained);
    EXPECT_EQ(outcome.ending, Ending::Undecided);
    EXPECT_EQ(outcome.record.kept, 0);
    EXPECT_EQ(outcome.primal.count, 1);
    EXPECT_GT(outcome.primal.sum, 0.05);
}
