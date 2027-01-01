#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "counting.hpp"
#include "edges.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/engine.hpp"
#include "ipm/fallback.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/solve.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Barrier;
using biyos::ipm::Counts;
using biyos::ipm::Exit;
using biyos::ipm::Fallback;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Monotone;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Ruling;
using biyos::ipm::Setup;
using biyos::ipm::Subproblem;
using biyos::ipm::Trial;
using biyos::stopping::Check;
using biyos::stopping::check_of;
using biyos::stopping::kFeasibility;
using biyos::stopping::Kind;
using biyos::stopping::kIterations;
using biyos::stopping::unchecked;
using biyos::test::Counting;
using biyos::test::equality;
using biyos::test::field_of;
using biyos::test::Quadratic;
using biyos::test::ray;

using Reals = std::vector<Real>;

constexpr Real kHeld = 5e-7;

class Holding final : public Barrier
{
  public:
    Real start() const noexcept override { return Monotone::kStart; }

  private:
    Real do_update(Real, const Subproblem &, Probe &) noexcept override { return kHeld; }
};

class Quitting final : public Globalization
{
  public:
    explicit Quitting(const Index &steps) : steps_(steps) {}

  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        if (taken_ == steps_)
        {
            return std::nullopt;
        }
        ++taken_;
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}

    const Index &steps_;
    Index taken_ = 0;
};

std::unique_ptr<Barrier> make_holding(const Lookup &)
{
    return std::make_unique<Holding>();
}

std::unique_ptr<Globalization> make_quitting(const Index &steps, const Lookup &)
{
    return std::make_unique<Quitting>(steps);
}

void expect_local(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

class Appraising final : public Exit
{
  public:
    explicit Appraising(std::vector<Claim> claims) : claims_(std::move(claims)) {}

    Ruling judge(const Iterate &) override { return {.accepted = true}; }
    Claim appraise(const Outcome &) override { return claims_.at(asked++); }

    std::size_t asked = 0;

  private:
    std::vector<Claim> claims_;
};

Check measured(Kind kind, std::string_view name, Real value)
{
    Check check = unchecked(kind);
    check.name = name;
    check.value = value;
    return check;
}

Outcome found_at(Real x, Index iterations)
{
    Outcome outcome{.iterate = Iterate(Counts{.variables = 1}, 0),
                    .report = {},
                    .iterations = iterations};
    outcome.iterate.x[0] = x;
    outcome.report.checks = {measured(Kind::Convergence, kFeasibility, x),
                             measured(Kind::Limit, kIterations, static_cast<Real>(iterations))};
    return outcome;
}

class FallbackTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.registry().add<Barrier>("holding", {}, make_holding);
        env.registry().add<Globalization>("quitting",
                                          {},
                                          std::bind_front(make_quitting, std::cref(steps)));
        const auto keep = [this](const Event &event) { warnings.push_back(event.text); };
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep);
    }

    Outcome solve(Quadratic &problem, Stopping preset, Exit *referee = nullptr)
    {
        Form form = Form::build(problem, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(form,
                                 Reals(static_cast<std::size_t>(problem.shape().variables), 1.0),
                                 env.registry(),
                                 lookup,
                                 preset,
                                 deadline,
                                 timing,
                                 referee);
    }

    void expect_kept(const Outcome &found, const Outcome &first)
    {
        expect_local(found);
        EXPECT_EQ(found.iterate.x, first.iterate.x);
        EXPECT_EQ(found.iterate.w, first.iterate.w);
        EXPECT_EQ(check_of(found.report, kIterations).value, static_cast<Real>(found.iterations));
        EXPECT_TRUE(warnings.empty());
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Index steps = 0;
    std::vector<std::string> warnings;
};

}

TEST_F(FallbackTest, Taken)
{
    Fallback fallback;
    EXPECT_FALSE(fallback.held());
    fallback.hold(found_at(1.0, 4), Claim::Local, 8);
    EXPECT_TRUE(fallback.held());
    EXPECT_FALSE(fallback.spent(7));
    EXPECT_TRUE(fallback.spent(8));
    const Outcome outcome = fallback.take(found_at(2.0, 8).report, 8);
    EXPECT_FALSE(fallback.held());
    EXPECT_EQ(outcome.iterate.x, Reals{1.0});
    EXPECT_EQ(outcome.iterations, 8);
    EXPECT_EQ(check_of(outcome.report, kFeasibility).value, 1.0);
    EXPECT_EQ(check_of(outcome.report, kIterations).value, 8.0);
}

TEST_F(FallbackTest, Closed)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    const Outcome found = solve(problem, Stopping::Auto);
    const Real threshold = Tolerances(lookup).gap().relative;
    expect_local(first);
    expect_local(found);
    EXPECT_GT(first.iterate.x[0], threshold);
    EXPECT_LE(found.iterate.x[0], threshold);
    EXPECT_GT(found.iterations, first.iterations);
}

TEST_F(FallbackTest, Pairless)
{
    Quadratic problem = equality();
    const Outcome first = solve(problem, Stopping::Kkt);
    const Outcome found = solve(problem, Stopping::Auto);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, first.iterations);
}

TEST_F(FallbackTest, Refused)
{
    options.set_string(Option::IpmGlobalize, "quitting");
    steps = 100;
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    steps = first.iterations;
    const Outcome found = solve(problem, Stopping::Auto);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, first.iterations);
}

TEST_F(FallbackTest, Limit)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    options.set_int(Option::IterationLimit, first.iterations);
    const Outcome found = solve(problem, Stopping::Auto);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, first.iterations);
}

TEST_F(FallbackTest, Spent)
{
    options.set_string(Option::IpmBarrier, "holding");
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    const Outcome found = solve(problem, Stopping::Auto);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, 2 * first.iterations);
}

TEST_F(FallbackTest, Refereed)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    Counting once(1);
    const Outcome found = solve(problem, Stopping::Auto, &once);
    expect_kept(found, first);
    EXPECT_GT(found.iterations, first.iterations);
    EXPECT_LE(found.iterations, 2 * first.iterations);
    EXPECT_GT(once.runs, 1);
}

TEST_F(FallbackTest, Proved)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    Appraising referee({Claim::Global});
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, first.iterations);
    EXPECT_EQ(referee.asked, 1);
}

TEST_F(FallbackTest, Weaker)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    const Outcome closed = solve(problem, Stopping::Auto);
    Appraising referee({Claim::Local, Claim::None});
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    expect_kept(found, first);
    EXPECT_EQ(found.iterations, closed.iterations);
    EXPECT_EQ(referee.asked, 2);
}

TEST_F(FallbackTest, Stronger)
{
    Quadratic problem = ray(1.0);
    const Outcome closed = solve(problem, Stopping::Auto);
    Appraising referee({Claim::None, Claim::Local});
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    EXPECT_EQ(found.iterate.x, closed.iterate.x);
    EXPECT_EQ(found.iterations, closed.iterations);
}

TEST_F(FallbackTest, Aimed)
{
    Quadratic problem = ray(1.0);
    const Outcome first = solve(problem, Stopping::Kkt);
    std::vector<Real> barriers;
    const auto keep = [&barriers](const Event &event)
    { barriers.push_back(std::stod(field_of(event, "mu"))); };
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep);
    solve(problem, Stopping::Auto);
    const auto last = static_cast<std::size_t>(first.iterations);
    ASSERT_GT(barriers.size(), last + 1);
    EXPECT_LT(barriers[last + 1], barriers[last]);
}
