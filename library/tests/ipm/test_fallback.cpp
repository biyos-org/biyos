#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "counting.hpp"
#include "edges.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/engine.hpp"
#include "ipm/fallback.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solving.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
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
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::ipm::Accepted;
using biyos::ipm::Barrier;
using biyos::ipm::Counts;
using biyos::ipm::Exit;
using biyos::ipm::Fallback;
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
using biyos::stopping::Misses;
using biyos::stopping::unchecked;
using biyos::test::Bound;
using biyos::test::Counting;
using biyos::test::equality;
using biyos::test::field_of;
using biyos::test::Quadratic;
using biyos::test::ray;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kHeld = 5e-7;
constexpr Real kSteep = 1e8;
constexpr Real kClose = 1e-6;
constexpr Index kTried = 40;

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

Real gap_at(const Iterate &iterate)
{
    const Real a = iterate.x[0];
    const Real b = iterate.x[1];
    const Reals inside{a, b, a + b - 2.0, a - b, b - a};
    Real gap = 0.0;
    for (std::size_t i = 0; i < inside.size(); ++i)
    {
        gap += std::abs(iterate.w[i] * inside[i]);
    }
    return gap;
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

class Pardoning final : public Exit
{
  public:
    Ruling judge(const Iterate &) override { return {.accepted = false, .excused = true}; }
};

class Measuring final : public Exit
{
  public:
    Ruling judge(const Iterate &iterate) override
    {
        gaps.push_back(gap_at(iterate));
        return {.accepted = true};
    }

    Reals gaps;
};

class Watching : public Exit
{
  public:
    Ruling judge(const Iterate &iterate) override
    {
        const Real product = iterate.w[0] * iterate.x[0];
        seen.push_back(iterate.x[0]);
        return {.accepted = std::abs(product) <= kClose, .excused = true};
    }

    Reals seen;
};

class Proving final : public Watching
{
  public:
    explicit Proving(std::ptrdiff_t after) : after_(after) {}

    Claim appraise(const Outcome &outcome) override
    {
        if (outcome.misses == Misses::Excused)
        {
            return Claim::Global;
        }
        const Real x = outcome.iterate.x[0];
        const auto found = std::ranges::find(closed, x);
        const std::ptrdiff_t index = found - closed.begin();
        if (found == closed.end())
        {
            closed.push_back(x);
        }
        return index >= after_ ? Claim::Global : Claim::Local;
    }

    Reals closed;

  private:
    std::ptrdiff_t after_;
};

class Doubting final : public Watching
{
  public:
    Claim appraise(const Outcome &outcome) override
    {
        const bool excused = outcome.misses == Misses::Excused;
        closed += excused ? 0 : 1;
        return excused ? Claim::Local : Claim::None;
    }

    int closed = 0;
};

struct Choice
{
    Misses held = Misses::Counted;
    Misses later = Misses::Counted;
    Claim sought = Claim::None;
    Claim claim = Claim::None;
    bool yields = false;
};

constexpr std::array kChoices{
    Choice{.held = Misses::Excused, .sought = Claim::Global, .claim = Claim::Local, .yields = true},
    Choice{.held = Misses::Excused, .sought = Claim::Local, .claim = Claim::Local, .yields = true},
    Choice{.held = Misses::Excused, .sought = Claim::Local, .claim = Claim::None, .yields = false},
    Choice{.held = Misses::Excused, .sought = Claim::None, .claim = Claim::None, .yields = true},
    Choice{.held = Misses::Excused,
           .later = Misses::Excused,
           .sought = Claim::Global,
           .claim = Claim::Local,
           .yields = false},
    Choice{.held = Misses::Excused,
           .later = Misses::Excused,
           .sought = Claim::Local,
           .claim = Claim::Local,
           .yields = true},
    Choice{.sought = Claim::Global, .claim = Claim::Local, .yields = false},
    Choice{.sought = Claim::Local, .claim = Claim::Global, .yields = true},
    Choice{.sought = Claim::None, .claim = Claim::None, .yields = true},
};

Row above(Reals linear, Real side)
{
    return {.function = {.linear = std::move(linear), .quadratic = {}},
            .bound = {.lower = side, .upper = kInfinity}};
}

Quadratic pinched(Real price)
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity});
    const std::vector<Row> rows{above({1.0, 1.0}, 2.0),
                                above({1.0, -1.0}, 0.0),
                                above({-1.0, 1.0}, 0.0)};
    return {{.linear = {price, 1.0 - price}, .quadratic = {}}, variables, rows};
}

Quadratic uneven()
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity});
    return {{.linear = {kSteep, 1.0}, .quadratic = {}}, variables, {}};
}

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

class FallbackTest : public biyos::test::Solving
{
  protected:
    void SetUp() override
    {
        Solving::SetUp();
        env.registry().add<Barrier>("holding", {}, make_holding);
        env.registry().add<Globalization>("quitting",
                                          {},
                                          std::bind_front(make_quitting, std::cref(steps)));
        const auto keep = [this](const Event &event) { warnings.push_back(event.text); };
        env.events().add_hook(EventKind::Message, EventLevel::Warning, keep);
    }

    void expect_kept(const Outcome &found, const Outcome &first)
    {
        expect_local(found);
        EXPECT_EQ(found.iterate.x, first.iterate.x);
        EXPECT_EQ(found.iterate.w, first.iterate.w);
        EXPECT_EQ(check_of(found.report, kIterations).value, static_cast<Real>(found.iterations));
        EXPECT_TRUE(warnings.empty());
    }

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

TEST_F(FallbackTest, Refuted)
{
    Fallback fallback;
    fallback.leave(found_at(1.0, 4), 8);
    EXPECT_TRUE(fallback.saddle());
    EXPECT_EQ(fallback.claim(), Claim::Local);
    fallback.prolong(12);
    fallback.prolong(10);
    EXPECT_EQ(fallback.last(), 12);
    EXPECT_FALSE(fallback.refuted());
    fallback.refute(20);
    EXPECT_TRUE(fallback.saddle());
    EXPECT_TRUE(fallback.refuted());
    EXPECT_EQ(fallback.claim(), Claim::None);
    EXPECT_EQ(fallback.last(), 20);
    EXPECT_TRUE(fallback.take(found_at(2.0, 20).report, 20).report.saddle);
}

TEST_F(FallbackTest, Excused)
{
    Fallback fallback;
    EXPECT_FALSE(fallback.excused());
    Outcome outcome = found_at(1.0, 4);
    outcome.misses = Misses::Excused;
    fallback.hold(std::move(outcome), Claim::Global, 8);
    EXPECT_TRUE(fallback.excused());
    EXPECT_EQ(fallback.iterate().x, Reals{1.0});
    Outcome closer = found_at(2.0, 6);
    fallback.swap(closer);
    EXPECT_FALSE(fallback.excused());
    EXPECT_EQ(fallback.iterate().x, Reals{2.0});
    EXPECT_EQ(closer.iterate.x, Reals{1.0});
    EXPECT_EQ(fallback.claim(), Claim::Global);
    EXPECT_TRUE(fallback.spent(8));
    fallback.allow(12);
    EXPECT_FALSE(fallback.spent(8));
    EXPECT_TRUE(fallback.spent(12));
}

TEST_F(FallbackTest, Yields)
{
    for (std::size_t k = 0; k < kChoices.size(); ++k)
    {
        SCOPED_TRACE(k);
        const Choice &choice = kChoices[k];
        Outcome held = found_at(1.0, 4);
        held.misses = choice.held;
        Outcome later = found_at(2.0, 6);
        later.misses = choice.later;
        Fallback fallback;
        fallback.hold(std::move(held), choice.sought, 8);
        EXPECT_EQ(fallback.yields(later, choice.claim), choice.yields);
    }
}

TEST_F(FallbackTest, Extended)
{
    Fallback fallback;
    fallback.hold(found_at(1.0, 4), Claim::Local, 8);
    fallback.extend(14);
    EXPECT_FALSE(fallback.spent(13));
    EXPECT_TRUE(fallback.spent(14));
    fallback.extend(28);
    EXPECT_TRUE(fallback.spent(14));
    Outcome closer = found_at(2.0, 14);
    fallback.swap(closer);
    fallback.extend(28);
    EXPECT_FALSE(fallback.spent(14));
    EXPECT_TRUE(fallback.spent(28));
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

TEST_F(FallbackTest, Crossed)
{
    Quadratic problem = ray(kSteep);
    for (const Stopping preset : {Stopping::Auto, Stopping::Gap})
    {
        const Outcome found = solve(problem, preset);
        expect_local(found);
        EXPECT_EQ(found.misses, Misses::Counted);
        EXPECT_LE(kSteep * std::abs(found.iterate.x[0]), Tolerances(lookup).gap().relative);
    }
}

TEST_F(FallbackTest, Pardoned)
{
    for (const Stopping preset : {Stopping::Auto, Stopping::Kkt, Stopping::Gap})
    {
        Quadratic problem = ray(1.0);
        Pardoning referee;
        const Outcome found = solve(problem, preset, &referee);
        expect_local(found);
        EXPECT_EQ(found.misses, Misses::Excused);
    }
}

TEST_F(FallbackTest, Nearer)
{
    const Real threshold = Tolerances(lookup).gap().relative;
    for (const Real price : {1e2, 1e3, 1e4, 1e5, 1e6, 1e7, kSteep})
    {
        SCOPED_TRACE(price);
        Quadratic problem = pinched(price);
        Measuring referee;
        const Outcome found = solve(problem, Stopping::Kkt, &referee);
        expect_local(found);
        EXPECT_LE(gap_at(found.iterate), (std::max)(referee.gaps.front(), threshold));
    }
}

TEST_F(FallbackTest, Stalled)
{
    options.set_string(Option::IpmGlobalize, "quitting");
    Quadratic problem = ray(kSteep);
    Reals excused;
    for (steps = 1; steps < kTried; ++steps)
    {
        const Outcome found = solve(problem, Stopping::Auto);
        if (found.report.claim == Claim::Local && found.misses == Misses::Excused)
        {
            excused.push_back(found.iterate.x[0]);
        }
    }
    ASSERT_FALSE(excused.empty());
    EXPECT_LT(excused.front(), 0.0);
    EXPECT_EQ(*std::ranges::min_element(excused), excused.front());
    EXPECT_EQ(solve(problem, Stopping::Auto).misses, Misses::Counted);
}

TEST_F(FallbackTest, Returned)
{
    Quadratic problem = uneven();
    Watching referee;
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    EXPECT_EQ(found.misses, Misses::Counted);
    EXPECT_LT(referee.seen.front(), 0.0);
    EXPECT_EQ(std::ranges::count(referee.seen, referee.seen.front()), 2);
}

TEST_F(FallbackTest, Doubted)
{
    Quadratic problem = ray(kSteep);
    for (const Stopping preset : {Stopping::Auto, Stopping::Gap})
    {
        Doubting referee;
        const Outcome found = solve(problem, preset, &referee);
        expect_local(found);
        EXPECT_EQ(found.misses, Misses::Excused);
        EXPECT_GT(referee.closed, 0);
    }
}

TEST_F(FallbackTest, Lapsed)
{
    Quadratic problem = ray(1e3);
    const Outcome first = solve(problem, Stopping::Kkt);
    std::vector<Claim> claims(kTried, Claim::None);
    claims.front() = Claim::Local;
    Appraising referee(claims);
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    expect_kept(found, first);
    EXPECT_EQ(found.misses, Misses::Excused);
    EXPECT_GT(referee.asked, 2);
}

TEST_F(FallbackTest, Claimless)
{
    Quadratic problem = ray(kSteep);
    const Outcome closed = solve(problem, Stopping::Auto);
    Appraising referee(std::vector<Claim>(kTried, Claim::None));
    const Outcome found = solve(problem, Stopping::Auto, &referee);
    EXPECT_EQ(found.misses, Misses::Counted);
    EXPECT_EQ(found.iterate.x, closed.iterate.x);
    EXPECT_EQ(found.iterations, closed.iterations);
}

TEST_F(FallbackTest, Sought)
{
    Quadratic problem = ray(kSteep);
    Proving soon(1);
    const Outcome proved = solve(problem, Stopping::Auto, &soon);
    EXPECT_EQ(proved.misses, Misses::Counted);
    EXPECT_EQ(soon.closed.size(), 2);
    EXPECT_EQ(proved.iterate.x[0], soon.closed.back());
    Proving never(kTried);
    const Outcome closer = solve(problem, Stopping::Auto, &never);
    EXPECT_EQ(closer.misses, Misses::Counted);
    EXPECT_EQ(closer.iterate.x[0], never.closed.front());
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
