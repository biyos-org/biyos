#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "hills.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/outcome.hpp"
#include "ipm/restore/restore.hpp"
#include "journal.hpp"
#include "quadratic.hpp"
#include "solving.hpp"
#include "twin.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Deadline;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Field;
using biyos::Index;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::ipm::Blocks;
using biyos::ipm::Correction;
using biyos::ipm::Engine;
using biyos::ipm::Exit;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Iterate;
using biyos::ipm::Outcome;
using biyos::ipm::Restoration;
using biyos::ipm::Resumed;
using biyos::ipm::roles_of;
using biyos::ipm::Ruling;
using biyos::stopping::Misses;
using biyos::stopping::slots_of;
using biyos::test::Bound;
using biyos::test::Breaking;
using biyos::test::capped_hill;
using biyos::test::Climbing;
using biyos::test::Diary;
using biyos::test::free_hill;
using biyos::test::high_ledge;
using biyos::test::hill;
using biyos::test::Journal;
using biyos::test::kBox;
using biyos::test::kFree;
using biyos::test::leaning;
using biyos::test::Ledge;
using biyos::test::narrow_ridge;
using biyos::test::Notes;
using biyos::test::Quadratic;
using biyos::test::Reals;
using biyos::test::ridge;
using biyos::test::Sinking;
using biyos::test::square;
using biyos::test::square_twice;
using biyos::test::steep_hill;
using biyos::test::Twin;
using biyos::test::valley;
using biyos::test::wide_hill;
using biyos::test::wide_start;

constexpr Real kNear = 1e-6;
constexpr std::string_view kLeft = "the point is a saddle and the solve leaves it";
constexpr std::string_view kStays = "no negative curvature is found at the point";
constexpr std::string_view kFault = "the objective is not finite";
constexpr std::string_view kOpen = "the convergence tests pass and the gap is still open";
constexpr std::string_view kStuck = "the line search found no acceptable step";
constexpr Bound kLong{.lower = -100.0, .upper = 100.0};

void expect_local(const Outcome &outcome)
{
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallySolved);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
}

void expect_open(const Outcome &outcome, TerminationStatus status)
{
    EXPECT_EQ(outcome.report.status, status);
    EXPECT_EQ(outcome.report.claim, Claim::None);
}

class ExitTest : public biyos::test::Solving
{
  protected:
    void SetUp() override
    {
        Solving::SetUp();
        const auto note = [this](const Event &event) { leave(event.text); };
        const auto count = [this](const Event &) { ++seen; };
        env.events().add_hook(EventKind::Message, EventLevel::Info, note);
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, count);
        const auto warned = [this](const Event &event) { warnings.push_back(event.text); };
        env.events().add_hook(EventKind::Message, EventLevel::Warning, warned);
    }

    void leave(std::string_view text)
    {
        if (text == kLeft)
        {
            reached = left == 0 ? seen - 1 : reached;
            ++left;
        }
    }

    void break_once(Breaking &problem)
    {
        const auto toggle = [&problem](const Event &event)
        { problem.broken = event.text == kLeft || (problem.broken && event.text != kFault); };
        env.events().add_hook(EventKind::Message, EventLevel::Debug, toggle);
    }

    void climb(Climbing &problem)
    {
        const auto rise = [&problem](const Event &event)
        {
            if (event.text == kLeft)
            {
                problem.climb();
            }
        };
        env.events().add_hook(EventKind::Message, EventLevel::Info, rise);
    }

    void sink(Sinking &problem, int after)
    {
        problem.slowing = 0.0;
        const auto note = [this, &problem, after](const Event &)
        { problem.fall = left == 1 && seen == reached + after ? -1.0 : problem.fall; };
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, note);
    }

    Outcome solve(Quadratic &problem,
                  const Reals &start,
                  Stopping preset = Stopping::Kkt,
                  Exit *referee = nullptr)
    {
        Form form = form_of(problem);
        return Solving::solve(form, start, preset, referee);
    }

    Outcome advance(Quadratic &problem, const Reals &start, Stopping preset = Stopping::Kkt)
    {
        solve(problem, start, preset);
        const Index limit = reached + 1;
        options.set_int(Option::IterationLimit, limit);
        left = 0;
        Outcome outcome = solve(problem, start, preset);
        EXPECT_EQ(outcome.iterations, limit);
        EXPECT_EQ(left, 1);
        return outcome;
    }

    int left = 0;
    int seen = 0;
    int reached = 0;
    std::vector<std::string> warnings;
};

class Fading final : public Exit
{
  public:
    explicit Fading(Breaking &problem) : problem_(problem) {}

    Ruling judge(const Iterate &) override { return {.accepted = true}; }
    Claim appraise(const Outcome &) override
    {
        ++asked_;
        problem_.convex = asked_ == 1;
        return asked_ == 1 ? Claim::Local : Claim::None;
    }

  private:
    Breaking &problem_;
    int asked_ = 0;
};

class Reciting final : public Exit
{
  public:
    explicit Reciting(std::vector<Claim> claims) : claims_(std::move(claims)) {}

    Ruling judge(const Iterate &) override { return {.accepted = true}; }
    Claim appraise(const Outcome &) override { return claims_.at(asked_++); }

  private:
    std::vector<Claim> claims_;
    std::size_t asked_ = 0;
};

class Waiting final : public Exit
{
  public:
    explicit Waiting(Index after) : left_(after) {}

    Ruling judge(const Iterate &) override
    {
        --left_;
        return {.accepted = left_ == 0};
    }
    Claim appraise(const Outcome &) override { return Claim::None; }

  private:
    Index left_;
};

class ResumeTest : public ExitTest
{
  protected:
    void SetUp() override
    {
        ExitTest::SetUp();
        engine = std::make_unique<Engine>(form,
                                          roles_of(env.registry(), lookup, form, timing),
                                          env.registry(),
                                          lookup,
                                          Stopping::Kkt,
                                          slots_of(Stopping::Kkt),
                                          deadline,
                                          timing);
    }

    Resumed resume(Real start, Real multiplier = kMu, Index after = 0)
    {
        Iterate from(form.counts(), Blocks(form).size());
        std::ranges::fill(from.x, start);
        std::ranges::fill(from.w, multiplier);
        Waiting exit(after);
        return engine->resume(from, kMu, {.first = 0}, exit);
    }

    static constexpr Real kMu = 1e-7;

    Quadratic problem = hill();
    Form form = form_of(problem);
    Deadline deadline{lookup, env.clock(), env.interrupt()};
    std::unique_ptr<Engine> engine;
};

std::string row_of(const Event &event)
{
    std::string row;
    for (const Field &field : event.fields)
    {
        row += field.name + "=" + field.value + " ";
    }
    return row;
}

class MemoryTest : public ExitTest
{
  protected:
    void SetUp() override
    {
        ExitTest::SetUp();
        const auto twin = [this](const Lookup &) { return std::make_unique<Twin>(notes); };
        env.registry().add<Correction>("twin", {}, twin);
        options.set_string(Option::IpmCorrect, "twin");
        const auto keep = [this](const Event &event)
        {
            rows.push_back(row_of(event));
            factors += std::stoi(std::ranges::find(event.fields, "factors", &Field::name)->value);
        };
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep);
    }

    Notes notes;
    std::vector<std::string> rows;
    Index factors = 0;
};

class Proving final : public Exit
{
  public:
    Ruling judge(const Iterate &) override { return {.accepted = true}; }
    Claim appraise(const Outcome &outcome) override
    {
        return outcome.report.claim == Claim::Local ? Claim::Global : Claim::None;
    }
    bool refutes(const Iterate &) override { return true; }
};

}

TEST_F(ExitTest, Main)
{
    Quadratic problem = hill();
    const Outcome outcome = solve(problem, {0.0});
    expect_local(outcome);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, kNear);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Corner)
{
    std::string notes;
    std::string after;
    const auto journal = [&notes](const Lookup &) { return std::make_unique<Journal>(notes); };
    env.registry().add<Globalization>("journal", {}, journal);
    options.set_string(Option::IpmGlobalize, "journal");
    const auto start = [&notes](const Event &event) { notes = event.text == kLeft ? "" : notes; };
    const auto read = [&](const Event &) { after = left == 1 && after.empty() ? notes : after; };
    env.events().add_hook(EventKind::Message, EventLevel::Info, start);
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, read);
    Quadratic problem = hill();
    solve(problem, {0.0});
    EXPECT_EQ(after, "reset augment ");
}

TEST_F(ExitTest, Pursued)
{
    options.set_double(Option::GapRel, 0.0);
    Quadratic problem = wide_hill(-2.0, {kBox});
    const Outcome outcome = solve(problem, wide_start(), Stopping::Auto);
    expect_local(outcome);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, kNear);
    EXPECT_EQ(left, 1);
    EXPECT_GT(outcome.iterations, Index{reached});
}

TEST_F(ExitTest, Faint)
{
    options.set_double(Option::GapRel, 1e-6);
    Quadratic problem = wide_hill(-1e-7, {kBox, kFree});
    const Outcome outcome = solve(problem, wide_start(), Stopping::Auto);
    expect_local(outcome);
    EXPECT_GT(std::abs(outcome.iterate.x[0]), 0.5);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Counted)
{
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt, Stopping::Gap})
    {
        SCOPED_TRACE(static_cast<int>(preset));
        left = 0;
        Quadratic problem = steep_hill();
        const Outcome outcome = solve(problem, {0.0, 1.0}, preset);
        expect_local(outcome);
        EXPECT_GT(std::abs(outcome.iterate.x[0]), 0.999);
        EXPECT_EQ(outcome.misses, Misses::Counted);
        EXPECT_EQ(left, 1);
    }
}

TEST_F(ExitTest, Once)
{
    int tests = 0;
    const auto count = [&tests](const Event &event) { tests += event.text == kStays ? 1 : 0; };
    env.events().add_hook(EventKind::Message, EventLevel::Debug, count);
    Quadratic problem = steep_hill(0.0, kFree);
    const Outcome outcome = solve(problem, {0.0, 1.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.misses, Misses::Counted);
    EXPECT_EQ(tests, 1);
}

TEST_F(ExitTest, Returned)
{
    Breaking problem = steep_hill<Breaking>();
    break_once(problem);
    const Outcome outcome = solve(problem, {0.0, 1.0}, Stopping::Auto);
    expect_open(outcome, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.misses, Misses::Excused);
    EXPECT_EQ(left, 1);
    EXPECT_EQ(warnings, std::vector<std::string>{std::string(kFault)});
}

TEST_F(ExitTest, Stuck)
{
    Climbing problem = wide_hill<Climbing>(-2.0, {kLong});
    climb(problem);
    const Outcome outcome = solve(problem, wide_start());
    expect_open(outcome, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(warnings, std::vector<std::string>{std::string(kStuck)});
}

TEST_F(ExitTest, Level)
{
    Climbing problem = steep_hill<Climbing>(-2.0, kLong);
    climb(problem);
    const Outcome outcome = solve(problem, {0.0, 1.0});
    expect_open(outcome, TerminationStatus::NotSolved);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Outranked)
{
    options.set_double(Option::GapAbs, 0.0);
    options.set_double(Option::GapRel, 0.0);
    Climbing problem = steep_hill<Climbing>(-2.0, kLong);
    climb(problem);
    const Outcome outcome = solve(problem, {0.0, 1.0}, Stopping::Auto);
    expect_open(outcome, TerminationStatus::NotSolved);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Higher)
{
    Climbing problem = square<Climbing>(1.0);
    climb(problem);
    const Outcome outcome = solve(problem, {0.0});
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Kept)
{
    Breaking problem = wide_hill<Breaking>(-1e-9, {kFree});
    break_once(problem);
    for (const Real accuracy : {1e-6, 1e-12})
    {
        SCOPED_TRACE(accuracy);
        left = 0;
        options.set_double(Option::GapRel, accuracy);
        options.set_double(Option::GapAbs, accuracy);
        const Outcome outcome = solve(problem, wide_start());
        expect_local(outcome);
        EXPECT_EQ(outcome.iterate.x[0], 0.0);
        EXPECT_EQ(left, 1);
    }
}

TEST_F(ExitTest, Reclosed)
{
    Breaking problem = steep_hill<Breaking>(-1e-9, kFree);
    break_once(problem);
    const Outcome outcome = solve(problem, {0.0, 1.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.misses, Misses::Counted);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Improved)
{
    Quadratic problem = free_hill(-1e-9);
    options.set_int(Option::IterationLimit, 50);
    const Outcome stopped = solve(problem, {0.0});
    expect_open(stopped, TerminationStatus::IterationLimit);
    EXPECT_GT(std::abs(stopped.iterate.x[0]), 100.0);
    EXPECT_GT(left, 1);
    options.drop(Option::IterationLimit);
    const Outcome outcome = solve(problem, {0.0});
    expect_open(outcome, TerminationStatus::NumericalTrouble);
    EXPECT_GT(std::abs(outcome.iterate.x[0]), 1e100);
}

TEST_F(ExitTest, Broken)
{
    options.set_double(Option::GapRel, 1e-2);
    Breaking problem = free_hill<Breaking>(-4e-3);
    const auto fault = [&](const Event &) { problem.broken = left == 1 && seen > reached + 10; };
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, fault);
    const Outcome outcome = solve(problem, {0.0});
    expect_open(outcome, TerminationStatus::NumericalTrouble);
    EXPECT_GT(std::abs(outcome.iterate.x[0]), 10.0);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Spent)
{
    options.set_double(Option::GapRel, 0.2);
    Quadratic problem = ridge();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.iterations, 2);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Bounded)
{
    options.set_double(Option::GapRel, 1.0);
    Sinking problem = capped_hill(-4e-3);
    sink(problem, 3);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.iterations, 2 * (reached + 2));
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Met)
{
    options.set_double(Option::GapRel, 1e-2);
    Sinking problem = capped_hill(-4e-3);
    sink(problem, 11);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_open(outcome, TerminationStatus::NotSolved);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Charged)
{
    options.set_double(Option::GapRel, 2e-2);
    Quadratic problem = narrow_ridge();
    const Outcome whole = solve(problem, {0.0, 0.0});
    expect_local(whole);
    EXPECT_NEAR(std::abs(whole.iterate.x[0]), 2e-3, kNear);
    options.set_int(Option::IterationLimit, reached + 2);
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.iterations, reached + 2);
}

TEST_F(ExitTest, Crossing)
{
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt})
    {
        SCOPED_TRACE(static_cast<int>(preset));
        left = 0;
        Quadratic problem = leaning();
        const Outcome outcome = solve(problem, {-50.0, 0.1, -0.12}, preset);
        expect_local(outcome);
        EXPECT_NEAR(outcome.iterate.x[1], 0.0, kNear);
        EXPECT_EQ(left, 1);
    }
}

TEST_F(ExitTest, Lost)
{
    Ledge problem = high_ledge();
    const Outcome outcome = solve(problem, {0.0, 1.0, 0.0}, Stopping::Auto);
    expect_open(outcome, TerminationStatus::NotSolved);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.misses, Misses::Excused);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Rows)
{
    Quadratic problem = ridge();
    const Outcome outcome = solve(problem, {0.0, 0.0});
    expect_local(outcome);
    EXPECT_NEAR(outcome.iterate.x[0] * outcome.iterate.x[0], 0.5, kNear);
    EXPECT_NEAR(outcome.iterate.x[1], 0.5, kNear);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Restoration)
{
    Quadratic problem = square(1.0);
    const Outcome outcome = solve(problem, {0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterations, seen - 1);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, kNear);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Restarted)
{
    std::string notes;
    const auto diary = [&notes](const Lookup &) { return std::make_unique<Diary>(notes); };
    env.registry().add<Restoration>("diary", {}, diary);
    options.set_string(Option::IpmRestore, "diary");
    Quadratic problem = square(1.0);
    solve(problem, {0.0});
    EXPECT_EQ(left, 1);
    EXPECT_EQ(notes, "start multipliers multipliers multipliers start ");
}

TEST_F(ExitTest, Dependent)
{
    int tests = 0;
    const auto count = [&tests](const Event &event) { tests += event.text == kStays ? 1 : 0; };
    env.events().add_hook(EventKind::Message, EventLevel::Debug, count);
    Quadratic problem = square_twice();
    expect_local(solve(problem, {2.0, 1.0}));
    EXPECT_EQ(tests, 0);
}

TEST_F(ExitTest, Flat)
{
    Quadratic problem = valley();
    const Outcome outcome = solve(problem, {1.0, 1.0});
    expect_local(outcome);
    EXPECT_NEAR(outcome.iterate.x[0], 0.0, kNear);
    EXPECT_EQ(left, 0);
}

TEST_F(ExitTest, Infeasible)
{
    Quadratic problem = square(-1.0);
    const Outcome outcome = solve(problem, {0.5});
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(outcome.report.claim, Claim::Local);
    EXPECT_NEAR(outcome.iterate.x[0], 0.0, 1e-3);
    EXPECT_EQ(left, 0);
}

TEST_F(ExitTest, Limit)
{
    Quadratic problem = hill();
    solve(problem, {0.0});
    ASSERT_EQ(left, 1);
    const Index limit = reached;
    options.set_int(Option::IterationLimit, limit);
    const Outcome outcome = solve(problem, {0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
    EXPECT_EQ(outcome.iterations, limit);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Stopped)
{
    Quadratic problem = square(1.0);
    solve(problem, {0.0});
    ASSERT_EQ(left, 1);
    options.set_int(Option::IterationLimit, Index{reached});
    solve(problem, {0.0});
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Ahead)
{
    Quadratic problem = hill();
    const Outcome outcome = advance(problem, {0.0});
    expect_open(outcome, TerminationStatus::IterationLimit);
    EXPECT_GT(std::abs(outcome.iterate.x[0]), 0.0);
    EXPECT_NE(outcome.iterate.w[0], outcome.iterate.w[1]);
}

TEST_F(ExitTest, Crossed)
{
    Quadratic problem = steep_hill();
    const Outcome outcome = advance(problem, {0.0, 1.0});
    expect_open(outcome, TerminationStatus::IterationLimit);
    EXPECT_GT(std::abs(outcome.iterate.x[0]), 0.0);
}

TEST_F(ExitTest, Outside)
{
    Ledge problem = high_ledge();
    const Outcome outcome = advance(problem, {0.0, 1.0, 0.0}, Stopping::Auto);
    expect_open(outcome, TerminationStatus::IterationLimit);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
}

TEST_F(ExitTest, Slight)
{
    options.set_double(Option::GapRel, 1e-2);
    Quadratic problem = free_hill(-4e-3);
    const Outcome outcome = advance(problem, {0.0});
    expect_local(outcome);
    EXPECT_EQ(outcome.iterate.x[0], 0.0);
}

TEST_F(ExitTest, Proved)
{
    Proving referee;
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt})
    {
        SCOPED_TRACE(static_cast<int>(preset));
        Quadratic problem = hill();
        const Outcome outcome = solve(problem, {0.0}, preset, &referee);
        expect_local(outcome);
        EXPECT_EQ(outcome.iterate.x[0], 0.0);
        EXPECT_EQ(left, 0);
    }
}

TEST_F(ExitTest, Refuted)
{
    Proving referee;
    Quadratic problem = square(1.0);
    const Outcome outcome = solve(problem, {0.0}, Stopping::Kkt, &referee);
    EXPECT_EQ(outcome.report.status, TerminationStatus::LocallyInfeasible);
    EXPECT_EQ(left, 0);
}

TEST_F(ExitTest, Turned)
{
    options.set_double(Option::GapRel, 0.0);
    Breaking problem = wide_hill<Breaking>(-2.0, {kBox});
    int last = 0;
    const auto turn = [&](const Event &event)
    {
        last = event.text == kOpen ? 2 * seen - 1 : last;
        problem.convex = seen < last;
    };
    env.events().add_hook(EventKind::Message, EventLevel::Debug, turn);
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, turn);
    const Outcome outcome = solve(problem, wide_start(), Stopping::Auto);
    expect_local(outcome);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, kNear);
    EXPECT_GE(left, 1);
}

TEST_F(ExitTest, Faded)
{
    Breaking problem = wide_hill<Breaking>(-2.0, {kBox});
    Fading referee(problem);
    const Outcome outcome = solve(problem, wide_start(), Stopping::Auto, &referee);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, kNear);
    EXPECT_EQ(left, 1);
}

TEST_F(ExitTest, Dropped)
{
    options.set_double(Option::GapRel, 0.0);
    Breaking problem = wide_hill<Breaking>(-1e-5, {kBox});
    Reciting referee({Claim::Local, Claim::None, Claim::Local, Claim::Local});
    int opened = 0;
    const auto drop = [&](const Event &event)
    {
        opened += event.text == kOpen ? 1 : 0;
        problem.drop = opened > 1 ? 1.0 : 0.0;
    };
    env.events().add_hook(EventKind::Message, EventLevel::Debug, drop);
    const Outcome outcome = solve(problem, wide_start(), Stopping::Auto, &referee);
    expect_local(outcome);
    EXPECT_NEAR(std::abs(outcome.iterate.x[0]), 1.0, 1e-3);
    EXPECT_EQ(opened, 3);
}

TEST_F(ResumeTest, Again)
{
    EXPECT_TRUE(resume(0.0).descended);
    EXPECT_FALSE(resume(0.5).descended);
    EXPECT_TRUE(resume(0.0).descended);
}

TEST_F(ResumeTest, Accepted)
{
    const Resumed alone = resume(0.0, 1.0);
    EXPECT_TRUE(alone.descended);
    EXPECT_FALSE(resume(0.5).descended);
    const Resumed accepted = resume(0.0, 1.0, alone.last);
    EXPECT_TRUE(accepted.exited);
    EXPECT_FALSE(accepted.descended);
}

TEST_F(MemoryTest, Stayed)
{
    Quadratic problem = steep_hill(0.0, kFree);
    const Outcome asked = solve(problem, {0.0, 1.0});
    const std::vector<std::string> before = std::exchange(rows, {});
    EXPECT_EQ(left, 0);
    EXPECT_EQ(notes.questions, 1);
    EXPECT_EQ(notes.apart, 0);
    notes.mute = true;
    const Outcome alone = solve(problem, {0.0, 1.0});
    EXPECT_EQ(notes.questions, 2);
    EXPECT_EQ(before, rows);
    EXPECT_EQ(asked.iterate.x, alone.iterate.x);
    EXPECT_EQ(asked.iterate.w, alone.iterate.w);
}

TEST_F(MemoryTest, Left)
{
    Quadratic bounded = hill();
    Quadratic curved = ridge();
    Quadratic restored = square(1.0);
    solve(bounded, {0.0});
    solve(curved, {0.0, 0.0});
    solve(restored, {0.0});
    EXPECT_EQ(left, 3);
    EXPECT_GE(notes.questions, 3);
    EXPECT_EQ(notes.apart, 0);
}

TEST_F(MemoryTest, Factors)
{
    Quadratic problem = hill();
    solve(problem, {0.0});
    EXPECT_EQ(left, 1);
    EXPECT_EQ(notes.questions, 1);
    EXPECT_EQ(factors, notes.factors);
}

TEST_F(ExitTest, Repeated)
{
    Quadratic problem = ridge();
    const Outcome first = solve(problem, {0.0, 0.0});
    const Outcome second = solve(problem, {0.0, 0.0});
    EXPECT_EQ(first.iterate.x, second.iterate.x);
    EXPECT_EQ(first.iterations, second.iterations);
}
