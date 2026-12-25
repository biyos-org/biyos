#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "enumeration.hpp"
#include "programs.hpp"
#include "random.hpp"
#include "runner.hpp"
#include "sampling.hpp"
#include "setting.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"
#include "simplex/form/scale.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

using biyos::Index;
using biyos::Real;
using biyos::basis::Status;
using biyos::simplex::Basis;
using biyos::simplex::Ending;
using biyos::simplex::Form;
using biyos::simplex::Outcome;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::Best;
using biyos::test::best_of;
using biyos::test::certifies;
using biyos::test::Engine;
using biyos::test::exactly;
using biyos::test::expect_optimal;
using biyos::test::form_of;
using biyos::test::kAllowance;
using biyos::test::kPositive;
using biyos::test::kPriced;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::random_program;
using biyos::test::residual_of;
using biyos::test::Runner;
using biyos::test::Setting;

constexpr int kPrograms = 1500;
constexpr int kLarge = 200;
constexpr std::uint64_t kSeed = 20261225;

const Program kKinds{
    .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}},
                  {.cost = 2.0, .range = {.lower = -1.0, .upper = 2.0}, .column = {{0, 1.0}}},
                  {.cost = -1.0, .range = at_most(3.0), .column = {{1, 2.0}, {2, 1.0}}},
                  {.cost = 0.5, .range = exactly(0.5), .column = {{0, -1.0}, {2, 3.0}}},
                  {.cost = 1.0, .range = kUnbounded, .column = {{1, 1.0}, {2, -1.0}}}},
    .rows = {{.range = at_least(2.0)},
             {.range = {.lower = -4.0, .upper = 5.0}, .constant = 1.0},
             {.range = exactly(1.0), .constant = -0.5},
             {.range = kUnbounded, .constant = 2.0}},
    .constant = 3.0,
};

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

Ending expected(const Best &best)
{
    if (best.primal)
    {
        return best.dual ? Ending::Optimal : Ending::DualInfeasible;
    }
    return Ending::Infeasible;
}

void expect_proved(const Program &program, const Outcome &outcome)
{
    if (outcome.ending == Ending::Optimal)
    {
        expect_optimal(program, outcome);
        return;
    }
    if (outcome.ending == Ending::Infeasible)
    {
        EXPECT_TRUE(certifies(program, outcome.ray));
        return;
    }
    EXPECT_EQ(outcome.ending, Ending::DualInfeasible);
}

void expect_answered(const Program &program, const Best &best, const Outcome &outcome)
{
    if (!best.primal && !best.dual && outcome.ending == Ending::DualInfeasible)
    {
        return;
    }
    if (outcome.ending == Ending::Undecided)
    {
        EXPECT_FALSE(best.primal && best.dual);
        return;
    }
    ASSERT_EQ(outcome.ending, expected(best));
    expect_proved(program, outcome);
    if (outcome.ending == Ending::Optimal)
    {
        EXPECT_NEAR(residual_of(program, outcome.point).objective, best.value, 1e-4);
    }
}

}

TEST(EngineTest, Kinds)
{
    const Best best = best_of(kKinds);
    ASSERT_TRUE(best.primal && best.dual);
    const Outcome outcome = Runner().solve(kKinds);
    expect_optimal(kKinds, outcome);
    EXPECT_NEAR(residual_of(kKinds, outcome.point).objective, best.value, kAllowance);
}

TEST(EngineTest, Sampled)
{
    Engine engine(kSeed);
    std::vector<int> endings(6, 0);
    for (int k = 0; k < kPrograms; ++k)
    {
        const Program program = random_program(engine, 4);
        const Outcome outcome = Runner().solve(program);
        expect_answered(program, best_of(program), outcome);
        ++endings[static_cast<std::size_t>(outcome.ending)];
        ASSERT_FALSE(HasFailure()) << "program " << k;
    }
    EXPECT_GT(endings[static_cast<std::size_t>(Ending::Optimal)], kPrograms / 4);
    EXPECT_GT(endings[static_cast<std::size_t>(Ending::Infeasible)], kPrograms / 50);
    EXPECT_GT(endings[static_cast<std::size_t>(Ending::DualInfeasible)], kPrograms / 50);
    EXPECT_LT(endings[static_cast<std::size_t>(Ending::Undecided)], kPrograms / 100);
}

TEST(EngineTest, Larger)
{
    Engine engine(kSeed);
    Index refactors = 0;
    Index doubts = 0;
    Index undecided = 0;
    for (int k = 0; k < kLarge; ++k)
    {
        const Program program = random_program(engine, 30);
        const Outcome outcome = Runner().solve(program);
        if (outcome.ending == Ending::Undecided)
        {
            ++undecided;
            continue;
        }
        expect_proved(program, outcome);
        ASSERT_FALSE(HasFailure()) << "program " << k;
        refactors += outcome.record.refactors;
        doubts += outcome.record.doubts;
    }
    EXPECT_GT(refactors, kLarge);
    EXPECT_GT(doubts, 0);
    EXPECT_LT(undecided, kLarge / 20);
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

TEST(EngineTest, Opening)
{
    const Outcome outcome = Runner().solve(kPriced);
    expect_optimal(kPriced, outcome);
    EXPECT_GT(outcome.record.opening, 0);
    EXPECT_NEAR(residual_of(kPriced, outcome.point).objective, best_of(kPriced).value, 1e-5);
}

TEST(EngineTest, Exact)
{
    for (Program program : {kKinds, kBoxes, kPriced})
    {
        program.allowance = 0.0;
        const Outcome outcome = Runner().solve(program);
        expect_optimal(program, outcome);
        EXPECT_NEAR(residual_of(program, outcome.point).objective, best_of(program).value, 1e-9);
    }
}

TEST(EngineTest, Scaled)
{
    Setting setting;
    Program program = kPriced;
    program.variables[0].column = {{0, 1024.0}, {1, 1024.0}};
    program.variables[0].cost = -1024.0;
    Form form = form_of(program);
    biyos::simplex::scale(form, setting.timing);
    Outcome outcome = Runner().solve(form);
    ASSERT_TRUE(std::ranges::any_of(form.exponents, [](int exponent) { return exponent != 0; }));
    unscale_primal(form, outcome.point.x);
    unscale_dual(form, outcome.point.d);
    const std::vector<Real> &d = outcome.point.d;
    outcome.point.y.assign(d.begin() + form.n(), d.end());
    expect_optimal(program, outcome);
    EXPECT_NEAR(residual_of(program, outcome.point).objective, best_of(program).value, 1e-5);
}

TEST(EngineTest, Deterministic)
{
    const Outcome first = Runner().solve(kPriced);
    const Outcome second = Runner().solve(kPriced);
    EXPECT_EQ(first.record.iterations, second.record.iterations);
    EXPECT_TRUE(std::ranges::equal(first.basis.header(), second.basis.header()));
    EXPECT_TRUE(std::ranges::equal(first.basis.statuses(), second.basis.statuses()));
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

TEST(EngineTest, EmptyColumn)
{
    Program program = kBoxes;
    program.variables.push_back({.cost = -1.0, .range = kPositive, .column = {}});
    EXPECT_EQ(Runner().solve(program).ending, Ending::DualInfeasible);
}

TEST(EngineTest, Settled)
{
    const Program program{
        .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}}},
                      {.cost = 1.0 + 1e-9, .range = kUnbounded, .column = {{0, 1.0}}}},
        .rows = {{.range = exactly(1.0)}},
    };
    const Outcome outcome = Runner().solve(program);
    expect_optimal(program, outcome);
    EXPECT_GT(outcome.record.opening, 0);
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

TEST(EngineTest, Unsure)
{
    const Program program{
        .variables = {{.cost = -2.0, .range = kUnbounded, .column = {{0, -1.0}, {1, -1.0}}},
                      {.cost = 6.0,
                       .range = kUnbounded,
                       .column = {{0, 3.0 + 0x1p-42}, {1, 3.0 + 0x1.8p-43}}}},
        .rows = {{.range = {.lower = -8.0, .upper = -2.0}}, {.range = exactly(-5.0)}},
    };
    const Outcome outcome = Runner().solve(program);
    EXPECT_GT(outcome.record.opening, 0);
    expect_optimal(program, outcome);
}

TEST(EngineTest, Recession)
{
    const Program below{
        .variables = {{.cost = -1.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0 - 0x1p-50}}},
                      {.cost = 0.0, .range = kUnbounded, .column = {{0, 1.0}, {1, 1.0}}}},
        .rows = {{.range = at_most(1.0)}, {.range = at_least(-1.0)}},
    };
    EXPECT_EQ(Runner().solve(below).ending, Ending::Undecided);
    const Program level{
        .variables = {{.cost = 1.0,
                       .range = kPositive,
                       .column = {{0, 3.0 + 0x3p-51}, {1, 1.0 + 0x1p-50}}},
                      {.cost = 2.0, .range = at_most(0.0), .column = {{0, 3.0}, {1, 1.0}}}},
        .rows = {{.range = {.lower = -6.0, .upper = -2.0}}, {.range = exactly(0.0)}},
    };
    EXPECT_EQ(Runner().solve(level).ending, Ending::Undecided);
}
