#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "enumeration.hpp"
#include "programs.hpp"
#include "random.hpp"
#include "runner.hpp"
#include "sampling.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace
{

using biyos::Index;
using biyos::Option;
using biyos::simplex::Ending;
using biyos::simplex::Outcome;
using biyos::test::at_least;
using biyos::test::Best;
using biyos::test::best_of;
using biyos::test::certifies;
using biyos::test::Engine;
using biyos::test::expect_optimal;
using biyos::test::kPositive;
using biyos::test::Program;
using biyos::test::random_program;
using biyos::test::residual_of;
using biyos::test::Runner;

constexpr int kPrograms = 400;
constexpr std::uint64_t kSeed = 2004;

const Program kSix{
    .variables =
        {{.cost = 0.0, .range = kPositive, .column = {{0, 0.4}, {1, 0.2}, {2, -1.4}, {3, -0.2}}},
         {.cost = 0.0, .range = kPositive, .column = {{0, -7.8}, {1, -1.4}, {2, 7.8}, {3, 0.4}}},
         {.cost = 1.0, .range = kPositive, .column = {{0, 1.0}}},
         {.cost = 1.0, .range = kPositive, .column = {{1, 1.0}}}},
    .rows = {{.range = at_least(2.3)},
             {.range = at_least(2.15)},
             {.range = at_least(-13.55)},
             {.range = at_least(-0.4)}},
};

const Program kEdge{
    .variables =
        {{.cost = 0.0, .range = kPositive, .column = {{0, 0.4}, {1, 0.2}, {2, -1.4}, {3, -0.2}}},
         {.cost = 0.0, .range = kPositive, .column = {{0, -7.8}, {1, -1.4}, {2, 7.8}, {3, 0.4}}},
         {.cost = 1.0, .range = kPositive, .column = {{1, -20.0}, {2, 156.0}, {3, 8.0}}}},
    .rows = {{.range = at_least(1.0)},
             {.range = at_least(1.75)},
             {.range = at_least(-12.25)},
             {.range = at_least(-0.5)}},
};

Runner strict()
{
    Runner runner;
    runner.env().options().set_double(Option::ComplAbs, 0.0);
    return runner;
}

void expect_best(const Program &program, const Outcome &outcome)
{
    const Best best = best_of(program);
    if (best.primal)
    {
        ASSERT_TRUE(best.dual);
        expect_optimal(program, outcome);
        EXPECT_NEAR(residual_of(program, outcome.point).objective, best.value, 1e-4);
    }
    else
    {
        ASSERT_EQ(outcome.ending, Ending::Infeasible);
        EXPECT_TRUE(certifies(program, outcome.ray));
    }
}

}

TEST(EngineTest, Cycling)
{
    for (const Program &program : {kSix, kEdge})
    {
        expect_best(program, Runner().solve(program));
        expect_best(program, strict().solve(program));
    }
}

TEST(EngineTest, Costless)
{
    Engine engine(kSeed);
    Index bland = 0;
    for (int k = 0; k < kPrograms; ++k)
    {
        Program program = random_program(engine, 5);
        for (Program::Variable &variable : program.variables)
        {
            variable.cost = 0.0;
        }
        const Outcome outcome = strict().solve(program);
        expect_best(program, outcome);
        ASSERT_FALSE(HasFailure()) << "program " << k;
        bland += outcome.record.bland;
    }
    EXPECT_GT(bland, 0);
}
