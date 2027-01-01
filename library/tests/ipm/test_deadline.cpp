#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "edges.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/solve.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <memory>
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
using biyos::FakeClock;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Form;
using biyos::ipm::Outcome;
using biyos::test::at_edge;
using biyos::test::concave;
using biyos::test::equality;
using biyos::test::linear;
using biyos::test::Quadratic;
using std::chrono::seconds;

using Reals = std::vector<biyos::Real>;

class DeadlineTest : public testing::Test
{
  protected:
    DeadlineTest() : DeadlineTest(std::make_unique<FakeClock>()) {}

    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        options.set_double(Option::TimeLimit, 1.0);
        const auto span = [this](const Event &event) { spanned(event); };
        const auto line = [this](const Event &) { announced(); };
        env.events().add_hook(EventKind::Span, EventLevel::Info, span);
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, line);
    }

    Outcome solve(Quadratic &problem, const Reals &start)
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
                                 nullptr);
    }

    void expire() { clock.advance_wall(seconds(2)); }

    void spanned(const Event &event)
    {
        if (at_edge(event, "ipm", "prepare", "end"))
        {
            ++prepares;
            if (late_prepare)
            {
                expire();
            }
        }
        if (at_edge(event, "linalg", "factor", "end"))
        {
            ++factors;
        }
        if (interrupting && at_edge(event, "linalg", "fronts", "begin"))
        {
            env.interrupt().request();
        }
    }

    void announced()
    {
        if (late_iteration)
        {
            expire();
        }
    }

    FakeClock &clock;
    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    bool late_prepare = false;
    bool late_iteration = false;
    bool interrupting = false;
    std::size_t prepares = 0;
    std::size_t factors = 0;

  private:
    explicit DeadlineTest(std::unique_ptr<FakeClock> owned) : clock(*owned), env(std::move(owned))
    {
    }
};

}

TEST_F(DeadlineTest, Setup)
{
    late_prepare = true;
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {1.0, 1.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::TimeLimit);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 0);
    EXPECT_EQ(prepares, 1U);
    EXPECT_EQ(factors, 0U);
}

TEST_F(DeadlineTest, Retry)
{
    late_iteration = true;
    options.set_string(Option::IpmCorrect, "inertia");
    Quadratic problem = concave();
    const Outcome outcome = solve(problem, {1.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::TimeLimit);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 0);
    EXPECT_EQ(factors, 1U);
}

TEST_F(DeadlineTest, Factor)
{
    interrupting = true;
    for (const std::string_view kkt : {"augmented", "normal"})
    {
        SCOPED_TRACE(kkt);
        factors = 0;
        options.set_string(Option::IpmKkt, kkt);
        Quadratic problem = linear();
        const Outcome outcome = solve(problem, {1.0, 0.5, 0.5});
        EXPECT_EQ(outcome.report.status, TerminationStatus::UserStop);
        EXPECT_EQ(outcome.report.claim, Claim::None);
        EXPECT_EQ(outcome.iterations, 0);
        EXPECT_EQ(factors, 1U);
    }
}

TEST_F(DeadlineTest, Start)
{
    interrupting = true;
    options.set_string(Option::IpmStart, "lsq");
    Quadratic problem = equality();
    const Outcome outcome = solve(problem, {1.0, 1.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::UserStop);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_EQ(outcome.iterations, 0);
    EXPECT_EQ(factors, 1U);
}
