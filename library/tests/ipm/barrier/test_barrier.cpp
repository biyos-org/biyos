#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/centrality.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/barrier/probing.hpp"
#include "ipm/barrier/quality.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/solve.hpp"
#include "ipm/step/step.hpp"
#include "pair.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"
#include "spans.hpp"
#include "tally.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <numbers>
#include <string_view>
#include <tuple>
#include <vector>

namespace
{

using biyos::BarrierMode;
using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::kTiniest;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Adaptive;
using biyos::ipm::Barrier;
using biyos::ipm::Blocks;
using biyos::ipm::Centrality;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Mode;
using biyos::ipm::Monotone;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Probing;
using biyos::ipm::Quality;
using biyos::ipm::Shift;
using biyos::ipm::Subproblem;
using biyos::solver::add_bricks;
using biyos::test::Bound;
using biyos::test::boxed;
using biyos::test::child;
using biyos::test::duplicated;
using biyos::test::failure;
using biyos::test::inequality;
using biyos::test::loose;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::ray;
using biyos::test::repeated;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::Tally;
using biyos::test::top;
using biyos::test::unused;

using Reals = std::vector<Real>;

constexpr Real kThreshold = 1e-6;
constexpr Real kNear = 1e-6;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Quadratic bounded()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = kInfinity}}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, rows};
}

Quadratic orthant()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = kInfinity}}};
    return {{.linear = {0.0, 0.0}, .quadratic = {}}, variables, rows};
}

struct Case
{
    Quadratic (*made)();
    Reals start;
};

std::vector<Case> slice()
{
    return {{boxed, {0.5, 0.5}},
            {inequality, {0.0, 0.0}},
            {repeated, {0.5, 0.5}},
            {duplicated, {0.0, 0.0}},
            {loose, {0.5, 0.0}},
            {unused, {0.5, 0.0}},
            {[] { return ray(1.0); }, {1.0}}};
}

biyos::Hook kept(std::vector<Event> &events)
{
    return [&events](const Event &event) { events.push_back(event); };
}

Index monotone_steps(const std::vector<Event> &iterations)
{
    Index count = 0;
    for (const Event &event : iterations)
    {
        for (const biyos::Field &entry : event.fields)
        {
            count += entry.name == "mode" && entry.value == "monotone" ? 1 : 0;
        }
    }
    return count;
}

class Gauge final : public Barrier
{
  public:
    Real start() const noexcept override { return 0.0; }

  private:
    Real do_update(Real mu, const Subproblem &subproblem, Probe &) noexcept override
    {
        return error_of(subproblem, mu);
    }
};

class Halving final : public Barrier
{
  public:
    Real start() const noexcept override { return 1.0; }

  private:
    Real do_update(Real mu, const Subproblem &, Probe &) noexcept override { return mu; }
    Real do_restored(Real mu) noexcept override { return mu / 2.0; }
};

constexpr Adaptive::Settings kSettings{.lowest = 1e-6,
                                       .highest = 1000.0,
                                       .mode = BarrierMode::Adaptive,
                                       .ratio = 0.9999,
                                       .window = 5,
                                       .fallback = 0.8};

class Constant final : public Adaptive
{
  public:
    using Adaptive::Adaptive;
    using Adaptive::range;

    Real value = 0.5;
    Index runs = 0;

  private:
    Real centering(Real, const Subproblem &, Probe &) noexcept override
    {
        ++runs;
        return value;
    }
};

class Scripted final : public Probe
{
  public:
    Scripted(const Form &form, Index size) : affine(form.counts(), size) {}

    const Iterate &direction(Real mu) override
    {
        target = mu;
        return affine;
    }

    Lengths lengths(const Iterate &, Real share) override
    {
        fraction = share;
        return taken;
    }

    Iterate affine;
    Lengths taken;
    Real target = -1.0;
    Real fraction = -1.0;
};

class Twin final : public Probe
{
  public:
    Twin(const Form &form, Index size) : affine(form.counts(), size), centred(form.counts(), size)
    {
    }

    const Iterate &direction(Real mu) override
    {
        targets.push_back(mu);
        return mu > 0.0 ? centred : affine;
    }

    Lengths lengths(const Iterate &, Real) override { return {}; }

    Iterate affine;
    Iterate centred;
    Reals targets;
};

struct Valley
{
    Real star;
    Real sigma;
    Adaptive::Range range;
};

void crossing(Twin &twin)
{
    twin.affine.x = {-1.0};
    twin.affine.w = {-1.0};
    twin.centred.x = {1.0};
    twin.centred.w = {-0.25};
}

class Trisection
{
  public:
    static constexpr Real kRatio = std::numbers::phi - 1.0;
    static constexpr Index kEvaluations = 12;
    static constexpr Real kWidth = 1e-2;

    explicit Trisection(Quality::Score &score) : score_(score) {}

    Real sigma(Adaptive::Range range)
    {
        const Real below = at(0.99);
        const Real above = at(1.0);
        lower_ = below <= above ? range.lowest : 1.0;
        upper_ = below <= above ? 1.0 : range.highest;
        left_ = {.sigma = upper_ - kRatio * (upper_ - lower_)};
        right_ = {.sigma = lower_ + kRatio * (upper_ - lower_)};
        left_.value = at(left_.sigma);
        right_.value = at(right_.sigma);
        while (evaluations_ < kEvaluations && upper_ - lower_ >= kWidth * upper_)
        {
            narrow();
        }
        return best_.sigma;
    }

  private:
    struct Point
    {
        Real sigma = 1.0;
        Real value = kInfinity;
    };

    Real at(Real sigma)
    {
        const Real value = score_.at(sigma);
        const Real found = std::isfinite(value) ? value : kInfinity;
        ++evaluations_;
        if (found < best_.value)
        {
            best_ = {.sigma = sigma, .value = found};
        }
        return found;
    }

    void narrow()
    {
        if (left_.value <= right_.value)
        {
            upper_ = right_.sigma;
            right_ = left_;
            left_.sigma = upper_ - kRatio * (upper_ - lower_);
            left_.value = at(left_.sigma);
            return;
        }
        lower_ = left_.sigma;
        left_ = right_;
        right_.sigma = lower_ + kRatio * (upper_ - lower_);
        right_.value = at(right_.sigma);
    }

    Quality::Score &score_;
    Index evaluations_ = 0;
    Point best_;
    Point left_;
    Point right_;
    Real lower_ = 0.0;
    Real upper_ = 0.0;
};

struct Comparison
{
    Real chosen;
    Real paper;
};

class Compared final : public Adaptive
{
  public:
    explicit Compared(std::vector<Comparison> &found) : Adaptive(kSettings), found_(found) {}

  private:
    void do_prepare(const Blocks &blocks) override { score_.prepare(blocks); }

    Real centering(Real average, const Subproblem &subproblem, Probe &probe) override
    {
        const Iterate &affine = probe.direction(0.0);
        const Iterate &centred = probe.direction(average);
        score_.aim(subproblem, affine, centred);
        const Range bounds = range(average, subproblem);
        const Real sigma = Quality::search(score_, bounds);
        const Real paper = Trisection(score_).sigma(bounds);
        found_.push_back({.chosen = score_.at(sigma), .paper = score_.at(paper)});
        return sigma;
    }

    Quality::Score score_;
    std::vector<Comparison> &found_;
};

class BarrierTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        barrier.prepare(blocks);
        gauge.prepare(blocks);
        halving.prepare(blocks);
        adaptive.prepare(blocks);
    }

    Subproblem subproblem(Real stationarity)
    {
        return {.u = u,
                .w = w,
                .stationarity = stationarity,
                .primal = 0.0,
                .scale = scale,
                .threshold = threshold,
                .error = phi};
    }

    Real error(const Subproblem &part, Real mu) { return gauge.update(mu, part, probe, timing).mu; }

    Real updated(Real mu, Real stationarity) { return shifted(mu, stationarity).mu; }

    Real adapted(Real error, Real mu)
    {
        phi = error;
        return adaptive.update(mu, subproblem(1.0), probe, timing).mu;
    }

    void aim(const Reals &dw)
    {
        script.affine.x = {-1.0};
        script.affine.w = dw;
        script.taken = {.primal = 0.5, .dual = 1.0};
    }

    Real probed(Barrier &rule, Real error)
    {
        phi = error;
        return rule.update(0.1, subproblem(1.0), script, timing).mu;
    }

    std::unique_ptr<Barrier> made(std::string_view name = "probing")
    {
        std::unique_ptr<Barrier> rule = env.registry().make<Barrier>(name, Lookup(options));
        rule->prepare(blocks);
        return rule;
    }

    Shift shifted(Real mu, Real stationarity)
    {
        return barrier.update(mu, subproblem(stationarity), probe, timing);
    }

    Outcome solved(Quadratic &model, const Reals &start, std::string_view rule)
    {
        return solved(model, start, rule, timing);
    }

    Outcome solved(Quadratic &model, const Reals &start, std::string_view rule, Timing timed)
    {
        options.set_string(Option::IpmBarrier, rule);
        const Lookup lookup(options);
        Form built = Form::build(model, lookup, timed);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(built,
                                 {.start = start},
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timed,
                                 nullptr);
    }

    Real sigma_at(Barrier &rule, Real xi)
    {
        rule.prepare(plane_blocks);
        u = {1.0, 1.0};
        w = {xi / (2.0 - xi), 1.0};
        phi = 1.0;
        return rule.update(0.1, subproblem(1.0), probe, timing).mu / plane_blocks.average(u, w);
    }

    void add_pair()
    {
        blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
        u = {1.0, 1.0, 1.0};
        w = {0.0, 0.0, 0.0};
        SetUp();
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = bounded();
    Form form = Form::build(problem, Lookup(options), timing);
    Blocks blocks{form};
    Quadratic plane = orthant();
    Form plane_form = Form::build(plane, Lookup(options), timing);
    Blocks plane_blocks{plane_form};
    Reals u{1.0};
    Reals w{0.0};
    Real scale = 1.0;
    Real threshold = kThreshold;
    Real phi = 0.0;
    Monotone barrier;
    Gauge gauge;
    Halving halving;
    Constant adaptive{kSettings};
    Tally probe;
    Scripted script{form, blocks.size()};
};

void expect_kept(Shift shift, Real mu)
{
    EXPECT_EQ(shift.mu, mu);
    EXPECT_FALSE(shift.changed);
}

}

TEST_F(BarrierTest, Start)
{
    ASSERT_EQ(blocks.size(), 1);
    EXPECT_EQ(barrier.start(), 0.1);
    EXPECT_EQ(barrier.mode(), Mode::Monotone);
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    EXPECT_FALSE(barrier.clipped());
    EXPECT_FALSE(adaptive.clipped());
}

TEST_F(BarrierTest, Sequence)
{
    const Reals sequence{0.1,
                         0.02,
                         0.002828427124746191,
                         1.5042412372345582e-4,
                         1.8449144625279508e-6,
                         1e-7};
    Real mu = barrier.start();
    EXPECT_EQ(mu, sequence[0]);
    for (std::size_t k = 1; k < sequence.size(); ++k)
    {
        mu = updated(mu, Barrier::kAccuracy * mu);
        EXPECT_DOUBLE_EQ(mu, sequence[k]) << "update " << k;
    }
}

TEST_F(BarrierTest, Switch)
{
    EXPECT_DOUBLE_EQ(updated(0.05, 0.5), 0.2 * 0.05);
    EXPECT_DOUBLE_EQ(updated(0.03, 0.3), 0.005196152422706632);
}

TEST_F(BarrierTest, Floor)
{
    const Real lowest = Tolerances::barrier_floor(kThreshold);
    EXPECT_EQ(updated(0.1, 0.0), lowest);
    EXPECT_EQ(updated(lowest, 0.0), lowest);
    EXPECT_EQ(updated(1e-9, 0.0), 1e-9);
}

TEST_F(BarrierTest, Zero)
{
    threshold = 0.0;
    scale = 1e6;
    EXPECT_EQ(updated(0.1, 0.0), kEpsilon);
}

TEST_F(BarrierTest, Tiny)
{
    threshold = 1e-20;
    EXPECT_LT(updated(0.1, 0.0), threshold);
}

TEST_F(BarrierTest, Failed)
{
    EXPECT_EQ(updated(0.1, 1.0 + 1e-12), 0.1);
    w = {1.2};
    EXPECT_EQ(updated(0.1, 0.0), 0.1);
}

TEST_F(BarrierTest, Loop)
{
    w = {0.011};
    EXPECT_DOUBLE_EQ(updated(0.1, 0.0), 1.5042412372345582e-4);
}

TEST_F(BarrierTest, Error)
{
    w = {0.5};
    EXPECT_EQ(error(subproblem(0.25), 0.1), 0.4);
    EXPECT_EQ(error(subproblem(0.75), 0.1), 0.75);
    Subproblem primal = subproblem(0.25);
    primal.primal = 0.5;
    EXPECT_EQ(error(primal, 0.1), 0.5);
    primal.primal = kNan;
    EXPECT_TRUE(std::isnan(error(primal, 0.1)));
    Subproblem scaled = subproblem(0.1);
    scaled.scale = 2.0;
    EXPECT_EQ(error(scaled, 0.1), 0.2);
}

TEST_F(BarrierTest, Gap)
{
    w = {1.05};
    EXPECT_DOUBLE_EQ(updated(0.1, 0.0), Barrier::kLinear * 0.1);
}

TEST_F(BarrierTest, Rested)
{
    w = {1.05};
    Subproblem rest = subproblem(0.0);
    EXPECT_DOUBLE_EQ(barrier.rested(0.1, rest).mu, Barrier::kLinear * 0.1);
    w = {5.0};
    expect_kept(barrier.rested(0.1, rest), 0.1);
    const Reals rounding{4.5};
    rest.rounding = rounding;
    EXPECT_DOUBLE_EQ(barrier.rested(0.1, rest).mu, Barrier::kLinear * 0.1);
    EXPECT_EQ(updated(0.1, 0.0), 0.1);
}

TEST_F(BarrierTest, RestedModes)
{
    w = {5.0};
    expect_kept(adaptive.rested(0.1, subproblem(0.0)), 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    w = {1.05};
    EXPECT_DOUBLE_EQ(adaptive.rested(0.1, subproblem(0.0)).mu, Barrier::kLinear * 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
}

TEST_F(BarrierTest, Block)
{
    add_pair();
    EXPECT_EQ(updated(0.1, 0.0), Tolerances::barrier_floor(kThreshold));
    w = {0.0, 0.0, 2.0};
    EXPECT_EQ(updated(0.1, 0.0), 0.1);
}

TEST_F(BarrierTest, Timing)
{
    add_pair();
    TimingTree timings;
    const Timing timed{env.stream(), timings};
    barrier.update(0.1, subproblem(0.0), probe, timed);
    barrier.update(0.1, subproblem(1.0), probe, timed);
    barrier.accepted(0.1);
    barrier.restored(0.1);
    EXPECT_EQ(spans(timings, TimingTree::kNone), (Spans{{"barrier", 2}}));
    EXPECT_TRUE(spans(timings, top(timings, "barrier")).empty());
}

TEST_F(BarrierTest, Unprepared)
{
    Monotone fresh;
    EXPECT_EQ(failure([&] { fresh.update(0.1, subproblem(0.0), probe, timing); }),
              "internal error: barrier: update before prepare");
    EXPECT_EQ(failure([&] { fresh.accepted(0.1); }),
              "internal error: barrier: accepted before prepare");
    EXPECT_EQ(failure([&] { fresh.restored(0.1); }),
              "internal error: barrier: restored before prepare");
}

TEST_F(BarrierTest, Events)
{
    const Shift decreased = shifted(0.1, Barrier::kAccuracy * 0.1);
    EXPECT_DOUBLE_EQ(decreased.mu, 0.02);
    EXPECT_TRUE(decreased.changed);
    expect_kept(shifted(0.1, 1.0 + 1e-12), 0.1);
    expect_kept(barrier.accepted(0.02), 0.02);
    expect_kept(barrier.restored(0.02), 0.02);
    EXPECT_DOUBLE_EQ(updated(0.02, Barrier::kAccuracy * 0.02), 0.002828427124746191);
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, Restored)
{
    const Shift restored = halving.restored(0.02);
    EXPECT_EQ(restored.mu, 0.01);
    EXPECT_TRUE(restored.changed);
    expect_kept(halving.accepted(0.02), 0.02);
}

TEST_F(BarrierTest, Modes)
{
    w = {0.04};
    EXPECT_EQ(adaptive.start(), Barrier::kStart);
    EXPECT_DOUBLE_EQ(adapted(1.0, 0.1), 0.02);
    EXPECT_DOUBLE_EQ(adapted(0.9, 0.02), 0.02);
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    w = {0.5};
    EXPECT_EQ(adapted(1.0, 0.02), kSettings.fallback * 0.04);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    EXPECT_EQ(adaptive.runs, 2);
    w = {0.011};
    phi = 0.99995;
    const Real decreased = adaptive.update(0.03, subproblem(0.0), probe, timing).mu;
    EXPECT_EQ(decreased, updated(0.03, 0.0));
    EXPECT_LT(decreased, 0.03);
    EXPECT_EQ(adapted(0.99995, 0.03), 0.03);
    EXPECT_EQ(adaptive.runs, 2);
    EXPECT_DOUBLE_EQ(adapted(0.9999, 0.03), 0.5 * 0.011);
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    EXPECT_EQ(adaptive.runs, 3);
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, Fallback)
{
    w = {1.0};
    adapted(1.0, 0.1);
    w = {0.005};
    phi = 2.0;
    const Real decreased = adaptive.update(0.1, subproblem(0.0), probe, timing).mu;
    EXPECT_EQ(decreased, updated(kSettings.fallback, 0.0));
    EXPECT_LT(decreased, kSettings.fallback * Barrier::kLinear);
}

TEST_F(BarrierTest, Frozen)
{
    w = {0.04};
    adapted(1.0, 0.1);
    adapted(2.0, 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    adapted(1.5, 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
}

TEST_F(BarrierTest, NotFinite)
{
    w = {0.04};
    adaptive.value = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(adapted(1.0, 0.1), updated(kSettings.fallback * 0.04, 1.0));
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    adaptive.value = 0.5;
    const Index runs = adaptive.runs;
    EXPECT_LT(adapted(2.0, 0.1), 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    EXPECT_EQ(adaptive.runs, runs);
}

TEST_F(BarrierTest, Reset)
{
    w = {0.04};
    adaptive.value = 1e-9;
    adapted(1.0, 0.1);
    EXPECT_TRUE(adaptive.clipped());
    adaptive.reset();
    EXPECT_FALSE(adaptive.clipped());
    adaptive.value = 0.5;
    adapted(1.0, 0.1);
    adapted(2.0, 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    adaptive.reset();
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    EXPECT_DOUBLE_EQ(adapted(4.0, 0.1), 0.02);
}

TEST_F(BarrierTest, Window)
{
    w = {0.04};
    adapted(3.0, 0.1);
    for (int k = 0; k < kSettings.window; ++k)
    {
        adapted(1.0, 0.1);
    }
    EXPECT_DOUBLE_EQ(adapted(2.0, 0.1), 0.02);
    EXPECT_EQ(adapted(2.0, 0.1), kSettings.fallback * 0.04);
}

TEST_F(BarrierTest, Free)
{
    Adaptive::Settings settings = kSettings;
    settings.mode = BarrierMode::Free;
    Constant free{settings};
    free.prepare(blocks);
    w = {0.04};
    for (const Real error : {1.0, 2.0, 4.0})
    {
        phi = error;
        EXPECT_DOUBLE_EQ(free.update(0.1, subproblem(1.0), probe, timing).mu, 0.02);
        EXPECT_EQ(free.mode(), Mode::Free);
    }
}

TEST_F(BarrierTest, Clip)
{
    w = {1.0};
    adaptive.value = 1e-9;
    EXPECT_EQ(adapted(1.0, 0.1), kSettings.lowest);
    EXPECT_TRUE(adaptive.clipped());
    adaptive.value = 1e5;
    EXPECT_EQ(adapted(0.5, 0.1), kSettings.highest);
    EXPECT_TRUE(adaptive.clipped());
    w = {0.0};
    const Index runs = adaptive.runs;
    EXPECT_EQ(adapted(0.25, 0.1), Tolerances::barrier_floor(kThreshold));
    EXPECT_EQ(adaptive.runs, runs);
    EXPECT_FALSE(adaptive.clipped());
    adaptive.value = 0.5;
    w = {1e-12};
    EXPECT_EQ(adapted(0.125, 0.1), Tolerances::barrier_floor(kThreshold));
    EXPECT_FALSE(adaptive.clipped());
}

TEST_F(BarrierTest, Sigma)
{
    w = {0.5};
    aim({-0.25});
    for (const auto &[power, mu] : {std::pair{3.0, 0.5 / 64.0}, std::pair{1.0, 0.125}})
    {
        Probing probing(kSettings, power, false);
        probing.prepare(blocks);
        EXPECT_EQ(probing.update(0.1, subproblem(1.0), script, timing).mu, mu);
    }
    EXPECT_EQ(script.target, 0.0);
    EXPECT_EQ(script.fraction, 1.0);
    EXPECT_EQ(u, Reals{1.0});
    EXPECT_EQ(w, Reals{0.5});
}

TEST_F(BarrierTest, Overshoot)
{
    w = {0.5};
    aim({0.0});
    script.taken = {.primal = 2.0, .dual = 1.0};
    Probing probing(kSettings, 2.5, false);
    probing.prepare(blocks);
    EXPECT_EQ(probing.update(0.1, subproblem(1.0), script, timing).mu, kSettings.lowest * 0.5);
    EXPECT_EQ(probing.mode(), Mode::Free);
}

TEST_F(BarrierTest, Options)
{
    add_bricks(env.registry(), env.pool());
    options.set_double(Option::BarrierPower, 2.0);
    options.set_double(Option::BarrierLowest, 0.01);
    options.set_double(Option::BarrierHighest, 2.0);
    options.set_double(Option::BarrierRatio, 0.5);
    options.set_int(Option::BarrierWindow, 1);
    options.set_double(Option::BarrierFallback, 0.25);
    w = {0.5};
    aim({-0.25});
    const std::unique_ptr<Barrier> rule = made();
    for (const Real error : {1.0, 0.4, 0.15, 0.19})
    {
        EXPECT_DOUBLE_EQ(probed(*rule, error), 0.03125);
        EXPECT_EQ(rule->mode(), Mode::Free);
    }
    EXPECT_EQ(probed(*rule, 0.3), updated(0.125, 1.0));
    EXPECT_EQ(rule->mode(), Mode::Monotone);
    script.affine.w = {-0.5};
    EXPECT_DOUBLE_EQ(probed(*made(), 1.0), 0.005);
    script.affine.x = {1.0};
    script.affine.w = {0.5};
    EXPECT_DOUBLE_EQ(probed(*made(), 1.0), 1.0);
}

TEST_F(BarrierTest, Choices)
{
    add_bricks(env.registry(), env.pool());
    options.set_double(Option::BarrierPower, 2.0);
    options.set_bool(Option::BarrierSafeguard, true);
    options.set_int(Option::BarrierMode, BIYOS_BARMODE_FREE);
    w = {0.5};
    aim({0.1});
    const std::unique_ptr<Barrier> rule = made();
    for (const Real error : {1.0, 2.0, 4.0})
    {
        EXPECT_DOUBLE_EQ(probed(*rule, error), 0.36);
        EXPECT_EQ(rule->mode(), Mode::Free);
    }
}

TEST_F(BarrierTest, Safeguard)
{
    w = {0.5};
    for (const auto &[dw, safeguard, mu] : {std::tuple{0.1, true, 0.6},
                                            std::tuple{0.1, false, 0.3},
                                            std::tuple{0.04, true, 0.54},
                                            std::tuple{0.025, true, 0.2625}})
    {
        aim({dw});
        Probing probing(kSettings, 1.0, safeguard);
        probing.prepare(blocks);
        EXPECT_DOUBLE_EQ(probing.update(0.1, subproblem(1.0), script, timing).mu, mu);
    }
    script.affine.x = {-0.5};
    script.affine.w = {0.1};
    script.taken = {.primal = 1.0, .dual = 0.5};
    Probing probing(kSettings, 1.0, true);
    probing.prepare(blocks);
    EXPECT_DOUBLE_EQ(probing.update(0.1, subproblem(1.0), script, timing).mu, 0.55);
}

TEST_F(BarrierTest, Degree)
{
    add_pair();
    w = {0.5, 0.5, 0.5};
    aim({0.02, 0.02, 0.02});
    Probing probing(kSettings, 1.0, true);
    probing.prepare(blocks);
    EXPECT_DOUBLE_EQ(probing.update(0.1, subproblem(1.0), script, timing).mu, 0.26);
}

TEST_F(BarrierTest, Probing)
{
    add_bricks(env.registry(), env.pool());
    options.set_string(Option::IpmCorrect, "inertia");
    for (const Case &item : slice())
    {
        Quadratic model = item.made();
        const Outcome monotone = solved(model, item.start, "monotone");
        const Outcome probing = solved(model, item.start, "probing");
        EXPECT_EQ(monotone.report.status, TerminationStatus::LocallySolved);
        EXPECT_EQ(probing.report.status, TerminationStatus::LocallySolved);
        EXPECT_LT(probing.iterations, monotone.iterations);
        ASSERT_EQ(probing.iterate.x.size(), monotone.iterate.x.size());
        for (std::size_t i = 0; i < probing.iterate.x.size(); ++i)
        {
            EXPECT_NEAR(probing.iterate.x[i], monotone.iterate.x[i], kNear);
        }
    }
}

TEST_F(BarrierTest, Range)
{
    EXPECT_EQ(adaptive.range(1.0, subproblem(1.0)).lowest, kSettings.lowest);
    EXPECT_EQ(adaptive.range(1.0, subproblem(1.0)).highest, kSettings.highest);
    EXPECT_DOUBLE_EQ(adaptive.range(1e-3, subproblem(1.0)).lowest, 1e-4);
    EXPECT_EQ(adaptive.range(1e-12, subproblem(1.0)).lowest, kSettings.highest);
    threshold = 0.0;
    EXPECT_EQ(adaptive.range(1e-3, subproblem(1.0)).lowest, kSettings.lowest);
}

TEST_F(BarrierTest, CentralityEdge)
{
    for (const Real xi : {0.0, 0.02})
    {
        Centrality rule(kSettings);
        EXPECT_DOUBLE_EQ(sigma_at(rule, xi), 0.8);
        EXPECT_FALSE(rule.clipped());
        EXPECT_EQ(rule.mode(), Mode::Free);
    }
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, CentralityClip)
{
    Centrality rule(kSettings);
    EXPECT_EQ(sigma_at(rule, 1.0), kSettings.lowest);
    EXPECT_TRUE(rule.clipped());
    EXPECT_EQ(rule.mode(), Mode::Free);
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, CentralityRatio)
{
    for (const Real ratio : {1.0, 1.5})
    {
        Centrality rule(kSettings);
        EXPECT_NEAR(sigma_at(rule, 0.05 / (0.05 + ratio)), 0.1 * ratio * ratio * ratio, kNear);
        EXPECT_FALSE(rule.clipped());
    }
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, CentralityNan)
{
    Centrality rule(kSettings);
    sigma_at(rule, kNan);
    EXPECT_EQ(rule.mode(), Mode::Monotone);
    EXPECT_FALSE(rule.clipped());
    EXPECT_EQ(probe.requests(), 0);
}

TEST_F(BarrierTest, CentralityOptions)
{
    add_bricks(env.registry(), env.pool());
    options.set_double(Option::BarrierLowest, 0.5);
    const std::unique_ptr<Barrier> rule = made("centrality");
    EXPECT_EQ(sigma_at(*rule, 1.0), 0.5);
    EXPECT_TRUE(rule->clipped());
}

TEST_F(BarrierTest, Centrality)
{
    add_bricks(env.registry(), env.pool());
    options.set_string(Option::IpmCorrect, "inertia");
    for (const Case &item : slice())
    {
        Quadratic model = item.made();
        TimingTree timings;
        const Outcome monotone = solved(model, item.start, "monotone");
        const Outcome centrality = solved(model, item.start, "centrality", {env.stream(), timings});
        EXPECT_EQ(centrality.report.status, TerminationStatus::LocallySolved);
        const std::size_t iteration = child(timings, top(timings, "engine"), "iteration");
        const std::size_t rule = child(timings, iteration, "barrier");
        ASSERT_NE(rule, TimingTree::kNone);
        EXPECT_EQ(timings.nodes()[rule].count, centrality.iterations);
        EXPECT_TRUE(spans(timings, rule).empty());
        const std::size_t solve = child(timings, iteration, "solve");
        ASSERT_NE(solve, TimingTree::kNone);
        EXPECT_LE(timings.nodes()[solve].count, 2 * centrality.iterations);
        ASSERT_EQ(centrality.iterate.x.size(), monotone.iterate.x.size());
        for (std::size_t i = 0; i < centrality.iterate.x.size(); ++i)
        {
            EXPECT_NEAR(centrality.iterate.x[i], monotone.iterate.x[i], kNear);
        }
    }
    options.set_int(Option::IterationLimit, 300);
    std::vector<Event> iterations;
    env.events().add_hook(EventKind::Iteration, EventLevel::Info, kept(iterations));
    Quadratic unbounded = ray(-1.0);
    const Outcome outcome = solved(unbounded, {1.0}, "centrality");
    EXPECT_EQ(outcome.report.status, TerminationStatus::NumericalTrouble);
    EXPECT_EQ(outcome.report.claim, Claim::None);
    EXPECT_GT(monotone_steps(iterations), 0);
}

TEST_F(BarrierTest, QualityScore)
{
    w = {0.5};
    scale = 2.0;
    Subproblem part = subproblem(1.0);
    part.primal = 0.5;
    Twin twin(form, blocks.size());
    crossing(twin);
    Quality::Score score;
    score.prepare(blocks);
    score.aim(part, twin.affine, twin.centred);
    EXPECT_DOUBLE_EQ(score.at(0.0), 0.2525125000390624);
    EXPECT_DOUBLE_EQ(score.at(0.5), 0.04161756249999999);
    EXPECT_DOUBLE_EQ(score.at(1.0), 0.0625);
    EXPECT_EQ(u, Reals{1.0});
    EXPECT_EQ(w, Reals{0.5});
}

TEST_F(BarrierTest, QualityEnds)
{
    w = {0.5};
    Twin twin(form, blocks.size());
    crossing(twin);
    Quality::Score score;
    score.prepare(blocks);
    score.aim(subproblem(1.0), twin.affine, twin.centred);
    EXPECT_EQ(Quality::search(score, {.lowest = 0.0, .highest = kInfinity}),
              Quality::search(score, {.lowest = kTiniest, .highest = kLargest}));
    EXPECT_EQ(Quality::search(score, {.lowest = kSettings.lowest, .highest = kInfinity}),
              Quality::search(score, {.lowest = kSettings.lowest, .highest = kLargest}));
}

TEST_F(BarrierTest, QualityModes)
{
    constexpr Real kSecond = 8.38;
    ASSERT_EQ(plane_blocks.size(), 2);
    Twin twin(plane_form, plane_blocks.size());
    twin.affine.x = {-0.5, 4.0};
    twin.affine.w = {-0.5, -2.0};
    twin.centred.x = {-2.0, 2.0};
    twin.centred.w = {-2.0, 2.0};
    u = {1.0, 1.0};
    w = {1.0, 1.0};
    phi = 1.0;
    Subproblem part = subproblem(1.0);
    part.primal = 1.0;
    Quality quality(kSettings);
    quality.prepare(plane_blocks);
    const Real mu = quality.update(0.1, part, twin, timing).mu;
    EXPECT_GT(mu, 0.2);
    EXPECT_LT(mu, 0.3);
    EXPECT_EQ(quality.mode(), Mode::Free);
    EXPECT_EQ(twin.targets, (Reals{0.0, 1.0}));
    Quality::Score score;
    score.prepare(plane_blocks);
    score.aim(part, twin.affine, twin.centred);
    EXPECT_LT(score.at(mu), score.at(kSecond));
    EXPECT_GT(Trisection(score).sigma({.lowest = kSettings.lowest, .highest = kSettings.highest}),
              1.0);
}

TEST_F(BarrierTest, QualityFlat)
{
    constexpr Real kSlope = 5e-9;
    constexpr Real kEdge = 0.19;
    u = {1.0, 1.0};
    w = {1.0 - kSlope * kEdge, 1.0};
    Twin twin(plane_form, plane_blocks.size());
    twin.centred.x = {0.0, -kSlope};
    Quality::Score score;
    score.prepare(plane_blocks);
    score.aim(subproblem(0.0), twin.affine, twin.centred);
    const Real sigma = Quality::search(score, {.lowest = 0.1, .highest = 1e8});
    EXPECT_EQ(score.at(sigma), score.at(1e8));
    EXPECT_LT(score.at(kEdge * 0.99), score.at(0.1));
    EXPECT_GT(score.at(kEdge * 0.99), score.at(1e8));
    EXPECT_DOUBLE_EQ(sigma, 0.19216108788497685);
}

TEST_F(BarrierTest, QualityValley)
{
    constexpr Real kSlope = 9e-4;
    constexpr Real kGap = 0.4;
    constexpr Real kResolved = 1.04;
    constexpr Adaptive::Range kDefault{.lowest = kSettings.lowest, .highest = kSettings.highest};
    const std::vector<Valley> valleys{{1.5e-6, 1.4973209073550055e-6, kDefault},
                                      {0.5, 0.4955053124100614, kDefault},
                                      {600.0, 605.49789649279933, kDefault},
                                      {24.0, 23.650231299245139, {.lowest = 1.0, .highest = 1e9}}};
    u = {1.0, 1.0};
    w = {1.0, kGap};
    for (const Valley &valley : valleys)
    {
        Twin twin(plane_form, plane_blocks.size());
        twin.centred.x = {-kSlope, 0.0};
        twin.centred.w = {0.0, (1.0 - kSlope * valley.star - kGap) / valley.star};
        Quality::Score score;
        score.prepare(plane_blocks);
        score.aim(subproblem(0.0), twin.affine, twin.centred);
        const Real sigma = Quality::search(score, valley.range);
        EXPECT_LT(std::abs(std::log(sigma / valley.star)), std::log(kResolved));
        EXPECT_DOUBLE_EQ(sigma, valley.sigma);
    }
}

TEST_F(BarrierTest, QualityNan)
{
    w = {0.04};
    phi = 1.0;
    script.affine.x = {kNan};
    script.affine.w = {kNan};
    Quality quality(kSettings);
    quality.prepare(blocks);
    const Real mu = quality.update(0.1, subproblem(1.0), script, timing).mu;
    EXPECT_EQ(script.target, 0.04);
    EXPECT_EQ(mu, updated(kSettings.fallback * 0.04, 1.0));
    EXPECT_EQ(quality.mode(), Mode::Monotone);
}

TEST_F(BarrierTest, QualityPartial)
{
    u = {0.0};
    w = {1e308};
    Twin twin(form, blocks.size());
    twin.affine.w = {1e308};
    twin.centred.w = {0.0};
    Quality::Score score;
    score.prepare(blocks);
    score.aim(subproblem(1.0), twin.affine, twin.centred);
    EXPECT_TRUE(std::isnan(score.at(kSettings.lowest)));
    const Real sigma =
        Quality::search(score, {.lowest = kSettings.lowest, .highest = kSettings.highest});
    EXPECT_TRUE(std::isfinite(score.at(sigma)));
}

TEST_F(BarrierTest, QualitySearch)
{
    add_bricks(env.registry(), env.pool());
    options.set_string(Option::IpmCorrect, "inertia");
    std::vector<Comparison> found;
    env.registry().add<Barrier>("compared",
                                {},
                                [&found](const Lookup &)
                                { return std::make_unique<Compared>(found); });
    for (const Case &item : slice())
    {
        Quadratic model = item.made();
        EXPECT_EQ(solved(model, item.start, "compared").report.status,
                  TerminationStatus::LocallySolved);
    }
    ASSERT_FALSE(found.empty());
    for (const Comparison &item : found)
    {
        EXPECT_LE(item.chosen, item.paper);
    }
}

TEST_F(BarrierTest, Quality)
{
    add_bricks(env.registry(), env.pool());
    options.set_string(Option::IpmCorrect, "inertia");
    for (const Case &item : slice())
    {
        Quadratic model = item.made();
        TimingTree timings;
        const Outcome probing = solved(model, item.start, "probing");
        const Outcome quality = solved(model, item.start, "quality", {env.stream(), timings});
        EXPECT_EQ(quality.report.status, TerminationStatus::LocallySolved);
        const std::size_t iteration = child(timings, top(timings, "engine"), "iteration");
        const std::size_t rule = child(timings, iteration, "barrier");
        ASSERT_NE(rule, TimingTree::kNone);
        EXPECT_EQ(timings.nodes()[rule].count, quality.iterations);
        EXPECT_EQ(spans(timings, rule), (Spans{{"solve", 2 * quality.iterations}}));
        ASSERT_EQ(quality.iterate.x.size(), probing.iterate.x.size());
        for (std::size_t i = 0; i < quality.iterate.x.size(); ++i)
        {
            EXPECT_NEAR(quality.iterate.x[i], probing.iterate.x[i], kNear);
        }
    }
}

TEST_F(BarrierTest, QualityOptions)
{
    add_bricks(env.registry(), env.pool());
    options.set_double(Option::BarrierLowest, 1.0);
    options.set_double(Option::BarrierHighest, 1.0);
    options.set_double(Option::BarrierFallback, 0.25);
    w = {0.5};
    phi = 1.0;
    Twin twin(form, blocks.size());
    twin.affine.x = {-1.0};
    twin.affine.w = {-0.25};
    twin.centred.x = {1.0};
    twin.centred.w = {-0.25};
    const std::unique_ptr<Barrier> rule = made("quality");
    EXPECT_EQ(rule->update(0.1, subproblem(1.0), twin, timing).mu, 0.5);
    EXPECT_EQ(rule->mode(), Mode::Free);
    twin.centred.x = {kNan};
    EXPECT_EQ(made("quality")->update(0.1, subproblem(1.0), twin, timing).mu,
              updated(0.25 * 0.5, 1.0));
}
