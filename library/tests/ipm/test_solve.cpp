#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/solve.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::ipm::Blocks;
using biyos::ipm::Exit;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Outcome;
using biyos::ipm::Ruling;
using biyos::stopping::check_of;
using biyos::stopping::kFeasibility;
using biyos::stopping::Verdict;
using biyos::test::Bound;
using biyos::test::Function;
using biyos::test::Quadratic;
using biyos::test::Row;

constexpr Real kSide = 4.0;
constexpr Real kWeight = 2.0;
constexpr Real kAllowance = kSide * 1e-6;
constexpr Real kNear = 1e-5;
constexpr std::array kGaps{1.25, 1.5, 1.75, 1.95};
constexpr const char *kMoved =
    "the sides move within the feasibility tolerance and the solve restarts";

Row total(Real weight, Real lower, Real upper)
{
    return {.function = {.linear = {weight, weight}, .quadratic = {}},
            .bound = {.lower = weight * lower, .upper = weight * upper}};
}

Row single(Real upper)
{
    return {.function = {.linear = {1.0, 0.0}, .quadratic = {}},
            .bound = {.lower = -kInfinity, .upper = upper}};
}

Quadratic over(const std::vector<Row> &rows, Bound box = {.lower = 0.0, .upper = 10.0})
{
    const Function objective{.linear = {1.0, 2.0}, .quadratic = {}};
    const std::vector<Bound> variables{box, box};
    return {objective, variables, rows};
}

Quadratic equalities(Real gap)
{
    return over({total(1.0, kSide, kSide), total(kWeight, kSide + gap, kSide + gap)});
}

Quadratic sides(Real gap)
{
    return over({total(1.0, -kInfinity, kSide), total(kWeight, kSide + gap, kInfinity)});
}

Quadratic mixed(Real gap)
{
    return over({single(3.0),
                 total(1.0, kSide, kSide),
                 total(kWeight, kSide + gap, kSide + gap),
                 single(9.0)});
}

Row line(Real first, Real second, Real side)
{
    return {.function = {.linear = {first, second}, .quadratic = {}},
            .bound = {.lower = side, .upper = side}};
}

Quadratic skewed(Real half)
{
    return over(
        {line(0.34, 0.59, -0.5495), line(-0.0035, -0.96, 1.38885), line(0.54, 1.58, -1.8051)},
        {.lower = -half, .upper = half});
}

class Shapes final : public Exit
{
  public:
    explicit Shapes(const Iterate &expected) : expected_(expected) {}

    Ruling judge(const Iterate &iterate) override
    {
        ++judged;
        match(iterate);
        return {.accepted = true};
    }

    Claim appraise(const Outcome &outcome) override
    {
        ++appraised;
        match(outcome.iterate);
        return outcome.report.claim;
    }

    int judged = 0;
    int appraised = 0;
    bool matched = true;

  private:
    void match(const Iterate &iterate)
    {
        matched = matched && iterate.x.size() == expected_.x.size() &&
                  iterate.s.size() == expected_.s.size() &&
                  iterate.lambda.size() == expected_.lambda.size() &&
                  iterate.w.size() == expected_.w.size();
    }

    const Iterate &expected_;
};

class SolveTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Message,
                              EventLevel::Info,
                              [this](const Event &event) { messages.push_back(event.text); });
    }

    Form form(Quadratic &problem) { return Form::build(problem, lookup, timing); }

    Outcome solve(Form &built, Exit *referee = nullptr, Stopping preset = Stopping::Kkt)
    {
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(built,
                                 std::vector<Real>{0.0, 0.0},
                                 env.registry(),
                                 lookup,
                                 preset,
                                 deadline,
                                 timing,
                                 referee);
    }

    Outcome solve(Quadratic problem)
    {
        Form built = form(problem);
        return solve(built);
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    std::vector<std::string> messages;
};

void expect_solved(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_EQ(check_of(outcome.report, kFeasibility).verdict, Verdict::Passed);
    ASSERT_EQ(outcome.iterate.x.size(), 2U);
    EXPECT_NEAR(outcome.iterate.x[0], kSide, kNear);
    EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
}

void expect_missed(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

TEST_F(SolveTest, Equalities)
{
    for (const Real gap : kGaps)
    {
        SCOPED_TRACE(gap);
        expect_solved(solve(equalities(gap * kAllowance)));
    }
}

TEST_F(SolveTest, Sides)
{
    for (const Real gap : kGaps)
    {
        SCOPED_TRACE(gap);
        expect_solved(solve(sides(gap * kAllowance)));
    }
}

TEST_F(SolveTest, Narrow)
{
    Quadratic problem = mixed(1.5 * kAllowance);
    Form built = form(problem);
    const Iterate expected(built.counts(), Blocks(built).size());
    Shapes referee(expected);
    const Outcome outcome = solve(built, &referee);
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_GT(referee.judged, 0);
    EXPECT_TRUE(referee.matched);
    EXPECT_EQ(outcome.iterate.s.size(), expected.s.size());
    EXPECT_EQ(outcome.iterate.w.size(), expected.w.size());
}

TEST_F(SolveTest, Appraised)
{
    Quadratic problem = mixed(1.5 * kAllowance);
    Form built = form(problem);
    const Iterate expected(built.counts(), Blocks(built).size());
    Shapes referee(expected);
    solve(built, &referee, Stopping::Auto);
    EXPECT_GT(referee.appraised, 0);
    EXPECT_TRUE(referee.matched);
}

TEST_F(SolveTest, Announced)
{
    solve(equalities(1.5 * kAllowance));
    EXPECT_GT(std::ranges::count(messages, kMoved), 0);
    messages.clear();
    solve(equalities(10.0 * kAllowance));
    EXPECT_EQ(std::ranges::count(messages, kMoved), 0);
}

TEST_F(SolveTest, Limit)
{
    const Outcome whole = solve(equalities(1.5 * kAllowance));
    const Index limit = whole.iterations - 1;
    options.set_int(Option::IterationLimit, static_cast<int>(limit));
    const Outcome cut = solve(equalities(1.5 * kAllowance));
    EXPECT_EQ(cut.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(cut.iterations, limit);
}

TEST_F(SolveTest, Wide)
{
    for (const Real half : {1e2, 1e4, 1e6, 1e8, kInfinity})
    {
        SCOPED_TRACE(half);
        messages.clear();
        expect_missed(solve(skewed(half)));
        EXPECT_EQ(std::ranges::count(messages, kMoved), 0);
    }
}

TEST_F(SolveTest, Apart)
{
    for (const Real gap : {2.2, 10.0})
    {
        SCOPED_TRACE(gap);
        expect_missed(solve(equalities(gap * kAllowance)));
        expect_missed(solve(sides(gap * kAllowance)));
    }
}

}
