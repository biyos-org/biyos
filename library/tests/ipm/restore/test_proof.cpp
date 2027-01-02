#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/outcome.hpp"
#include "ipm/solve.hpp"
#include "ipm/utils/trial.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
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
using biyos::ipm::Accepted;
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
using biyos::test::Quadratic;
using biyos::test::receding;
using biyos::test::Row;

constexpr Real kFar = 1e5;
constexpr Real kTiny = 5e-7;
constexpr Real kMissed = 1e-5;
constexpr std::size_t kMany = 40;
constexpr Bound kFree{.lower = -kInfinity, .upper = kInfinity};

Quadratic spread(Bound box)
{
    std::vector<Real> tiny(kMany + 1, kTiny);
    std::vector<Real> unit(kMany + 1, 0.0);
    tiny.back() = 0.0;
    unit.back() = 1.0;
    const std::vector<Row> rows{{.function = {.linear = tiny, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = -kMissed}},
                                {.function = {.linear = unit, .quadratic = {}}, .bound = kFree}};
    std::vector<Bound> variables(kMany + 1, box);
    variables.back() = kFree;
    return {{.linear = std::vector<Real>(kMany + 1), .quadratic = {}}, variables, rows};
}

Row above(Real side)
{
    return {.function = {.linear = {0.0, 1.0}, .quadratic = {}},
            .bound = {.lower = side, .upper = kInfinity}};
}

class Broken final : public Quadratic
{
  public:
    explicit Broken(Real edge)
        : Quadratic({.linear = {0.0, 0.0}, .quadratic = {}},
                    std::vector<Bound>(2, kFree),
                    std::vector<Row>{above(2.0 * edge)}),
          edge_(edge)
    {
    }

    void jacobian(std::span<const Real> x, std::span<Real> values) override
    {
        Quadratic::jacobian(x, values);
        if (x[1] > edge_)
        {
            std::ranges::fill(values, std::numeric_limits<Real>::quiet_NaN());
        }
    }

  private:
    Real edge_;
};

class Closed final : public Globalization
{
  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths, Real) override { return std::nullopt; }
    bool do_acceptable(const Measures &, Real) const noexcept override { return false; }
    void do_reset() noexcept override {}
};

class Refuting final : public Exit
{
  public:
    Ruling judge(const Iterate &) override { return {.accepted = true}; }
    bool refutes(const Iterate &point) override
    {
        points.push_back(point.x[0]);
        return true;
    }

    std::vector<Real> points;
};

class Ranking final : public Exit
{
  public:
    explicit Ranking(Real best) : best_(best) {}

    Ruling judge(const Iterate &) override { return {}; }
    std::optional<Real> share(const Iterate &point) override
    {
        return std::abs(point.x[1] - best_);
    }

  private:
    Real best_;
};

std::unique_ptr<Globalization> make_closed(const Lookup &)
{
    return std::make_unique<Closed>();
}

class ProofTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.registry().add<Globalization>("closed", {}, make_closed);
        options.set_string(Option::IpmGlobalize, "closed");
    }

    Outcome solve(Quadratic problem, const std::vector<Real> &start, Exit *referee = nullptr)
    {
        return run(problem, start, referee);
    }

    Outcome run(Quadratic &problem, const std::vector<Real> &start, Exit *referee)
    {
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(form,
                                 {.start = start},
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timing,
                                 referee);
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

void expect_missed(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

void expect_met(const Outcome &outcome)
{
    EXPECT_NE(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(check_of(outcome.report, kFeasibility).verdict, Verdict::Passed);
}

}

TEST_F(ProofTest, Receding)
{
    expect_met(solve(receding(0.0), {kFar, 1.0 / kFar}));
    expect_missed(solve(receding(-1.0), {kFar, 1.0 / kFar}));
}

TEST_F(ProofTest, Refuted)
{
    Refuting referee;
    const Outcome outcome = solve(receding(0.0), {kFar, 1.0 / kFar}, &referee);
    expect_missed(outcome);
    EXPECT_EQ(referee.points, std::vector{outcome.iterate.x[0]});
}

TEST_F(ProofTest, Ranked)
{
    constexpr Real kSmall = 1.0 / kFar;
    Real least = kInfinity;
    for (Index limit = 0; limit < 16; ++limit)
    {
        options.set_int(Option::IterationLimit, limit);
        least = (std::min)(least, solve(receding(0.0), {kFar, kSmall}).iterate.x[1]);
        Ranking referee(kSmall);
        EXPECT_EQ(solve(receding(0.0), {kFar, kSmall}, &referee).iterate.x[1], kSmall) << limit;
    }
    EXPECT_LT(least, kSmall);
}

TEST_F(ProofTest, Broken)
{
    const std::vector<Real> start{0.0, 1.0};
    Broken problem(start[1]);
    Ranking referee(0.0);
    EXPECT_EQ(run(problem, start, &referee).iterate.x, start);
}

TEST_F(ProofTest, Spread)
{
    const std::vector<Real> start(kMany + 1);
    expect_met(solve(spread(kFree), start));
    expect_missed(solve(spread({.lower = 0.0, .upper = 1.0}), start));
}
