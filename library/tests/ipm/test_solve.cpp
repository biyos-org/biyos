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
#include "ipm/globalize/globalize.hpp"
#include "ipm/solve.hpp"
#include "ipm/step/step.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Factory;
using biyos::Hook;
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
using biyos::ipm::Accepted;
using biyos::ipm::Blocks;
using biyos::ipm::Exit;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Measures;
using biyos::ipm::Outcome;
using biyos::ipm::Ruling;
using biyos::ipm::Setup;
using biyos::ipm::Trial;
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
constexpr Real kFar = 100.0;
constexpr Real kNoise = 1e-6;
constexpr Band kStrict{.absolute = 0.0, .relative = 0.0};
constexpr std::array kGaps{1.25, 1.5, 1.75, 1.95};
constexpr const char *kMoved =
    "the sides move within the feasibility tolerance and the solve restarts";
constexpr const char *kRested = "the last steps prove no progress";
constexpr const char *kRefused = "the line search found no acceptable step";
constexpr const char *kUnrestored = "the restoration phase stopped without an acceptable point";
constexpr const char *kSettled = "no step improves the point, which passes the convergence tests";
constexpr Index kAlways = (std::numeric_limits<Index>::max)();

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

Quadratic capped()
{
    return over({total(1.0, -kInfinity, kSide)}, {.lower = -1.0, .upper = 10.0});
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

Quadratic pinned()
{
    const Function objective{.linear = {0.0, 1.0}, .quadratic = {}};
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 10.0},
                                       {.lower = 1.0, .upper = 10.0}};
    const Bound exact{.lower = 9999.0033,
                      .upper = kInfinity,
                      .own = {.absolute = 0.0, .relative = 1e-12}};
    const Row nearly{.function = {.linear = {1e4, -1.0}, .quadratic = {}}, .bound = exact};
    const std::vector<Row> rows{line(1.0, 0.0, 1.0), nearly};
    return {objective, variables, rows};
}

Quadratic large(Real miss)
{
    const Function objective{.linear = {0.0, 1.0}, .quadratic = {}};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{line(1.99, 0.0, 1.99 * 0x1p50 + miss)};
    return {objective, variables, rows};
}

Quadratic parallel()
{
    const Function objective{.linear = {0.0, 0.0}, .quadratic = {}};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity, .own = kStrict},
                                       {.lower = -kInfinity, .upper = 1.0, .own = kStrict}};
    const Row tight{
        .function = {.linear = {387.7404094528733, -18.47250096689021}, .quadratic = {}},
        .bound = {.lower = 609.2745985544092,
                  .upper = 609.2745985544092,
                  .own = {.absolute = 0.0, .relative = 6.216490559407818e-07}}};
    const Row loose{
        .function = {.linear = {67559034.75454564, -3218607.873722783}, .quadratic = {}},
        .bound = {.lower = 106158597.83240181,
                  .upper = 106158597.83240181,
                  .own = {.absolute = 0.0, .relative = 1.0}}};
    const std::vector<Row> rows{tight, loose};
    return {objective, variables, rows};
}

Quadratic exact()
{
    const Function objective{.linear = {0.0, 0.0}, .quadratic = {}};
    const std::vector<Bound> variables(2, {.lower = -kInfinity, .upper = kInfinity});
    const Row open{.function = {.linear = {1.39e-4, 1.0}, .quadratic = {}},
                   .bound = {.lower = -kInfinity, .upper = kInfinity}};
    const Row row{.function = {.linear = {-6.4e-5, -300.0}, .quadratic = {}},
                  .bound = {.lower = 1.0, .upper = 1.0, .own = kStrict}};
    const std::vector<Row> rows{open, row};
    return {objective, variables, rows};
}

class Drifting final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    void rows(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::rows(x, values);
        for (Real &value : values)
        {
            value += drift;
        }
    }

    Real drift = 0.0;
};

Hook drifting(Drifting &problem)
{
    return [&problem](const Event &event)
    {
        if (event.text == kMoved)
        {
            problem.drift = kFar;
        }
    };
}

class Refusing final : public Globalization
{
  public:
    explicit Refusing(bool refused) : refused_(refused) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (refused_)
        {
            return std::nullopt;
        }
        return Accepted{.lengths = lengths};
    }
    bool do_acceptable(const Measures &, Real) const noexcept override { return !refused_; }
    void do_reset() noexcept override {}

    bool refused_;
};

Factory<Globalization> refusing(Index &left)
{
    return [&left](const Lookup &) { return std::make_unique<Refusing>(left-- > 0); };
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

class Restarted final : public Exit
{
  public:
    Restarted(const std::vector<std::string> &messages, Ruling ruling)
        : messages_(messages), ruling_(ruling)
    {
    }

    Ruling judge(const Iterate &) override
    {
        const bool restarted = std::ranges::find(messages_, kMoved) != messages_.end();
        return restarted ? ruling_ : Ruling{};
    }

  private:
    const std::vector<std::string> &messages_;
    Ruling ruling_;
};

class SolveTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.registry().add<Globalization>("refusing", {}, refusing(refusals));
        env.events().add_hook(EventKind::Message,
                              EventLevel::Info,
                              [this](const Event &event) { messages.push_back(event.text); });
    }

    Form form(Quadratic &problem) { return Form::build(problem, lookup, timing); }

    Outcome solve(Form &built,
                  Exit *referee = nullptr,
                  Stopping preset = Stopping::Kkt,
                  const std::vector<Real> &start = {0.0, 0.0})
    {
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(built,
                                 {.start = start},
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

    void refuse(Index engines)
    {
        refusals = engines;
        options.set_string(Option::IpmGlobalize, "refusing");
    }

    Outcome refused(Index engines)
    {
        refuse(engines);
        return solve(capped());
    }

    std::ptrdiff_t count(const char *text) const { return std::ranges::count(messages, text); }

    Index refusals = 0;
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
    EXPECT_GT(count(kMoved), 0);
    messages.clear();
    solve(equalities(10.0 * kAllowance));
    EXPECT_EQ(count(kMoved), 0);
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
        EXPECT_EQ(count(kMoved), 0);
    }
}

TEST_F(SolveTest, Rested)
{
    Quadratic problem = pinned();
    Form built = form(problem);
    const Outcome outcome = solve(built, nullptr, Stopping::Kkt, {1.0, 5.7});
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_NEAR(outcome.iterate.x[0], 1.0, kNear);
    EXPECT_NEAR(outcome.iterate.x[1], 1.0, kNear);
    EXPECT_EQ(count(kMoved), 1);
    EXPECT_EQ(count(kRested), 0);
}

TEST_F(SolveTest, Parallel)
{
    const Outcome outcome = solve(parallel());
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
}

TEST_F(SolveTest, Large)
{
    for (const Real miss : {0.25, 0.5, 0.75, 1.0})
    {
        SCOPED_TRACE(miss);
        const Outcome outcome = solve(large(miss));
        EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
        EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
    }
    EXPECT_EQ(count(kMoved), 0);
}

TEST_F(SolveTest, Exact)
{
    const Outcome outcome = solve(exact());
    EXPECT_NE(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::None);
}

TEST_F(SolveTest, Noisy)
{
    options.set_double(Option::FdNoise, kNoise);
    const Outcome solved = solve(mixed(1.5 * kAllowance));
    EXPECT_EQ(solved.report.status, TerminationStatus::LocallySolved);
    expect_missed(solve(equalities(2.2 * kAllowance)));
}

TEST_F(SolveTest, Refused)
{
    const Outcome outcome = refused(1);
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_EQ(count(kMoved), 1);
    EXPECT_EQ(count(kRefused), 0);
}

TEST_F(SolveTest, Held)
{
    const Outcome outcome = refused(kAlways);
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 1);
    EXPECT_EQ(count(kMoved), 1);
    EXPECT_EQ(count(kRefused), 1);
}

TEST_F(SolveTest, Unrestored)
{
    refuse(1);
    Quadratic problem = capped();
    Form built = form(problem);
    const Outcome outcome = solve(built, nullptr, Stopping::Kkt, {kSide, kSide});
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_EQ(count(kMoved), 1);
    EXPECT_EQ(count(kUnrestored), 0);
}

TEST_F(SolveTest, Accepted)
{
    refuse(kAlways);
    Quadratic problem = capped();
    for (const Ruling ruling : {Ruling{.accepted = true}, Ruling{.excused = true}})
    {
        messages.clear();
        Form built = form(problem);
        Restarted referee(messages, ruling);
        const Outcome outcome = solve(built, &referee);
        EXPECT_EQ(count(kMoved), 1);
        EXPECT_EQ(count(kSettled), 1);
        EXPECT_EQ(count(kRefused), 0);
        EXPECT_TRUE(outcome.stuck.empty());
    }
}

TEST_F(SolveTest, Stopped)
{
    options.set_int(Option::IterationLimit, 1);
    const Outcome outcome = refused(1);
    EXPECT_EQ(outcome.report.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 1);
    EXPECT_EQ(count(kRefused), 0);
}

TEST_F(SolveTest, Contradicted)
{
    refuse(1);
    const Function objective{.linear = {1.0, 2.0}, .quadratic = {}};
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = 10.0});
    const std::vector<Row> rows{total(1.0, -kInfinity, kSide)};
    Drifting problem(objective, variables, rows);
    env.events().add_hook(EventKind::Message, EventLevel::Info, drifting(problem));
    Form built = Form::build(problem, lookup, timing);
    const Outcome outcome = solve(built, nullptr, Stopping::Kkt, {1.0, 1.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(check_of(outcome.report, kFeasibility).verdict, Verdict::Passed);
    EXPECT_GT(outcome.iterations, 0);
    EXPECT_EQ(count(kMoved), 1);
    EXPECT_EQ(count(kRefused), 1);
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
