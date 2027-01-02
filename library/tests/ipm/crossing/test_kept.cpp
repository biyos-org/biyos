#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/outcome.hpp"
#include "ipm/spread.hpp"
#include "ipm/step/step.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "sinking.hpp"
#include "solving.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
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
using biyos::ipm::Accepted;
using biyos::ipm::Barrier;
using biyos::ipm::Blocks;
using biyos::ipm::Exit;
using biyos::ipm::Form;
using biyos::ipm::Globalization;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Monotone;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Ruling;
using biyos::ipm::Setup;
using biyos::ipm::Spread;
using biyos::ipm::Subproblem;
using biyos::ipm::Trial;
using biyos::stopping::Misses;
using biyos::test::Bound;
using biyos::test::equality;
using biyos::test::Quadratic;
using biyos::test::ray;
using biyos::test::ray_row;
using biyos::test::Sinking;

constexpr Real kSteep = 1e8;
constexpr Real kPrice = 1e5;
constexpr Real kEase = 0.7;
constexpr Real kFirst = 1e-3;
constexpr Real kFall = 1e-9;
constexpr Real kLeast = 1e-12;
constexpr Real kNone = std::numeric_limits<Real>::quiet_NaN();
constexpr Index kLong = 1000;
constexpr Index kAlways = (std::numeric_limits<Index>::max)();
constexpr std::string_view kBack =
    "the bounds the point crosses move back within the gap tolerance";
constexpr std::string_view kOpen = "the convergence tests pass and the gap is still open";
constexpr std::string_view kFault = "the gap stays open: the objective is not finite";

class Easing final : public Barrier
{
  public:
    Real start() const noexcept override { return Monotone::kStart; }

  private:
    Real do_update(Real mu, const Subproblem &, Probe &) noexcept override
    {
        return std::exchange(fresh_, false) ? kFirst : (std::max)(kLeast, kEase * mu);
    }
    void do_reset() noexcept override { fresh_ = true; }

    bool fresh_ = false;
};

class Accepting final : public Globalization
{
  private:
    void do_prepare(const Setup &) override {}
    std::optional<Accepted> do_accept(Trial &, Lengths lengths, Real) override
    {
        return Accepted{.lengths = lengths};
    }
    void do_reset() noexcept override {}
};

std::unique_ptr<Barrier> make_easing(const Lookup &)
{
    return std::make_unique<Easing>();
}

std::unique_ptr<Globalization> make_accepting(const Lookup &)
{
    return std::make_unique<Accepting>();
}

struct Claims
{
    Claim first = Claim::Global;
    Claim later = Claim::Global;
};

struct Point
{
    Real x = 0.0;
    Index iterations = 0;
};

class Excusing final : public Exit
{
  public:
    explicit Excusing(Claims claims, Index excused = kAlways) : claims_(claims), excused_(excused)
    {
    }

    Ruling judge(const Iterate &iterate) override
    {
        const bool excused = biyos::to_index(judged.size()) < excused_;
        if (excused)
        {
            judged.push_back(iterate.x[0]);
        }
        return {.accepted = false, .excused = excused};
    }

    Claim appraise(const Outcome &outcome) override
    {
        const Claim claim = appraised.empty() ? claims_.first : claims_.later;
        appraised.push_back({.x = outcome.iterate.x[0], .iterations = outcome.iterations});
        return claim;
    }

    std::vector<Real> taken() const
    {
        std::vector<Real> values;
        std::ranges::transform(appraised, std::back_inserter(values), &Point::x);
        return values;
    }

    std::vector<Real> judged;
    std::vector<Point> appraised;

  private:
    Claims claims_;
    Index excused_;
};

class Reading final : public Exit
{
  public:
    Ruling judge(const Iterate &) override { return {}; }

    Claim appraise(const Outcome &outcome) override
    {
        misses.push_back(outcome.misses);
        return Claim::None;
    }

    bool refutes(const Iterate &point) override
    {
        pairs.push_back(biyos::to_index(point.w.size()));
        return point.x[0] > 0.0;
    }

    std::optional<Real> share(const Iterate &point) override
    {
        pairs.push_back(biyos::to_index(point.w.size()));
        return point.x[0];
    }

    std::vector<Misses> misses;
    std::vector<Index> pairs;
};

class Breaking final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    Real objective(std::span<const Real> x) override
    {
        return broken ? kNone : Quadratic::objective(x);
    }

    bool broken = false;
};

template <class Kind = Quadratic> Kind uneven()
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity});
    return {{.linear = {kSteep, 1.0}, .quadratic = {}}, variables, {}};
}

std::vector<Real> halvings(const std::vector<Real> &judged)
{
    std::vector<Real> kept{judged.front()};
    for (const Real x : judged)
    {
        if (2.0 * std::abs(x) <= std::abs(kept.back()))
        {
            kept.push_back(x);
        }
    }
    return kept;
}

class KeptTest : public biyos::test::Solving
{
  protected:
    void SetUp() override
    {
        Solving::SetUp();
        env.registry().add<Barrier>("easing", {}, make_easing);
        env.registry().add<Globalization>("accepting", {}, make_accepting);
        const auto count = [this](const Event &) { ++iterations; };
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, count);
        const auto note = [this](const Event &event)
        {
            if (event.text == kBack)
            {
                moves.push_back(iterations);
            }
        };
        env.events().add_hook(EventKind::Message, EventLevel::Info, note);
    }

    Outcome sink(Stopping preset, Index limit)
    {
        Sinking problem = ray_row<Sinking>(kPrice);
        problem.slowing = kEase;
        const auto fall = [&](const Event &event)
        { problem.fall = event.text == kBack && moves.size() == 1 ? kFall : problem.fall; };
        const int hook = env.events().add_hook(EventKind::Message, EventLevel::Info, fall);
        options.set_int(Option::IterationLimit, limit);
        iterations = -1;
        moves.clear();
        const Outcome found = solve(problem, preset);
        env.events().delete_hook(hook);
        return found;
    }

    Index iterations = -1;
    std::vector<Index> moves;
};

}

TEST_F(KeptTest, Halved)
{
    options.set_string(Option::IpmBarrier, "easing");
    Quadratic problem = ray(kSteep);
    Excusing referee({});
    const Outcome found = solve(problem, Stopping::Kkt, &referee);
    const std::vector<Real> kept = referee.taken();
    EXPECT_GT(kept.size(), 2U);
    EXPECT_EQ(kept, halvings(referee.judged));
    EXPECT_EQ(found.misses, Misses::Excused);
    EXPECT_EQ(found.iterate.x[0], kept.back());
    const auto stale = std::ranges::adjacent_find(referee.appraised,
                                                  std::ranges::greater_equal{},
                                                  &Point::iterations);
    EXPECT_EQ(stale, referee.appraised.end());
}

TEST_F(KeptTest, Weaker)
{
    options.set_string(Option::IpmBarrier, "easing");
    Quadratic problem = ray(kSteep);
    Excusing referee({.later = Claim::Local});
    const Outcome found = solve(problem, Stopping::Kkt, &referee);
    EXPECT_GT(referee.appraised.size(), 1U);
    EXPECT_EQ(found.iterate.x[0], referee.appraised.front().x);
    EXPECT_EQ(found.iterations, 2 * (referee.appraised.front().iterations + 1));
}

TEST_F(KeptTest, Refused)
{
    options.set_string(Option::IpmBarrier, "easing");
    Quadratic problem = ray(kSteep);
    Excusing referee({}, 3);
    const Outcome found = solve(problem, Stopping::Kkt, &referee);
    const std::vector<Real> kept = referee.taken();
    EXPECT_EQ(referee.judged.size(), 3U);
    EXPECT_EQ(kept, halvings(referee.judged));
    EXPECT_EQ(found.iterate.x[0], kept.back());
}

TEST_F(KeptTest, Last)
{
    Quadratic problem = uneven();
    Excusing whole({.first = Claim::Local});
    solve(problem, Stopping::Auto, &whole);
    ASSERT_FALSE(moves.empty());
    options.set_int(Option::IterationLimit, moves.front() + 1);
    Excusing cut({.first = Claim::Local});
    const Outcome found = solve(problem, Stopping::Auto, &cut);
    const std::vector<Real> kept = cut.taken();
    ASSERT_EQ(kept.size(), 2U);
    EXPECT_NE(kept.front(), kept.back());
    EXPECT_EQ(found.iterate.x[0], kept.back());
}

TEST_F(KeptTest, Limit)
{
    Quadratic problem = ray(kSteep);
    solve(problem, Stopping::Auto);
    ASSERT_EQ(moves.size(), 1U);
    const Index closed = moves.front();
    for (const Index limit : {closed, closed + 1})
    {
        SCOPED_TRACE(limit);
        options.set_int(Option::IterationLimit, limit);
        moves.clear();
        const Outcome found = solve(problem, Stopping::Auto);
        EXPECT_EQ(found.iterations, limit);
        EXPECT_EQ(found.report.claim, Claim::Local);
        EXPECT_EQ(found.misses, Misses::Excused);
        EXPECT_EQ(moves.empty(), limit == closed);
    }
}

TEST_F(KeptTest, Trouble)
{
    options.set_string(Option::IpmGlobalize, "accepting");
    Breaking problem = uneven<Breaking>();
    const auto toggle = [&problem](const Event &event)
    { problem.broken = event.text == kOpen || (problem.broken && event.text != kFault); };
    env.events().add_hook(EventKind::Message, EventLevel::Debug, toggle);
    const Outcome found = solve(problem, Stopping::Auto);
    EXPECT_EQ(moves.size(), 1U);
    EXPECT_EQ(found.report.claim, Claim::Local);
    EXPECT_EQ(found.misses, Misses::Counted);
}

TEST_F(KeptTest, Allowed)
{
    const Outcome found = sink(Stopping::Auto, kLong);
    ASSERT_FALSE(moves.empty());
    EXPECT_GT(found.iterations, 2 * (moves.front() + 1));
    EXPECT_EQ(found.report.claim, Claim::Local);
    EXPECT_EQ(found.misses, Misses::Counted);
}

TEST_F(KeptTest, Improved)
{
    for (const Stopping preset : {Stopping::Auto, Stopping::Gap})
    {
        SCOPED_TRACE(static_cast<int>(preset));
        const Index last = sink(preset, kLong).iterations - 1;
        ASSERT_FALSE(moves.empty());
        const Outcome first = sink(preset, moves.front() + 1);
        const Outcome later = sink(preset, last);
        EXPECT_EQ(first.misses, Misses::Excused);
        EXPECT_EQ(later.misses, Misses::Excused);
        EXPECT_EQ(later.report.claim, Claim::Local);
        EXPECT_LT(2.0 * std::abs(later.iterate.s[0]), std::abs(first.iterate.s[0]));
    }
}

TEST_F(KeptTest, Spread)
{
    Quadratic problem = equality();
    const Form form = form_of(problem);
    const Form wide = form.spread(0.5, lookup);
    Reading referee;
    Spread exit(form, wide, &referee);
    for (const Misses misses : {Misses::Excused, Misses::Counted})
    {
        exit.appraise({.iterate = Iterate(wide.counts(), Blocks(wide).size()),
                       .report = {},
                       .iterations = 0,
                       .misses = misses});
    }
    EXPECT_EQ(referee.misses, (std::vector{Misses::Excused, Misses::Counted}));
    Iterate point(wide.counts(), Blocks(wide).size());
    EXPECT_FALSE(exit.refutes(point));
    point.x[0] = 1.0;
    EXPECT_TRUE(exit.refutes(point));
    EXPECT_EQ(exit.share(point), 1.0);
    EXPECT_NE(Blocks(form).size(), Blocks(wide).size());
    EXPECT_EQ(referee.pairs, std::vector<Index>(3, Blocks(form).size()));
}
