#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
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
#include "ipm/barrier/monotone.hpp"
#include "ipm/barrier/probing.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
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
#include <string_view>
#include <tuple>
#include <vector>

namespace
{

using biyos::BarrierMode;
using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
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
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Mode;
using biyos::ipm::Monotone;
using biyos::ipm::Outcome;
using biyos::ipm::Probe;
using biyos::ipm::Probing;
using biyos::ipm::Shift;
using biyos::ipm::Subproblem;
using biyos::solver::add_bricks;
using biyos::test::Bound;
using biyos::test::boxed;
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

    Real value = 0.5;
    Index calls = 0;

  private:
    Real centering(Real, const Subproblem &, Probe &) noexcept override
    {
        ++calls;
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

    std::unique_ptr<Barrier> made()
    {
        std::unique_ptr<Barrier> rule = env.registry().make<Barrier>("probing", Lookup(options));
        rule->prepare(blocks);
        return rule;
    }

    Shift shifted(Real mu, Real stationarity)
    {
        return barrier.update(mu, subproblem(stationarity), probe, timing);
    }

    Outcome solved(Quadratic &model, const Reals &start, std::string_view rule)
    {
        options.set_string(Option::IpmBarrier, rule);
        const Lookup lookup(options);
        Form built = Form::build(model, lookup, timing);
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return biyos::ipm::solve(built,
                                 start,
                                 env.registry(),
                                 lookup,
                                 Stopping::Kkt,
                                 deadline,
                                 timing);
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
    TimingTree calls;
    const Timing timed{env.stream(), calls};
    barrier.update(0.1, subproblem(0.0), probe, timed);
    barrier.update(0.1, subproblem(1.0), probe, timed);
    barrier.accepted(0.1);
    barrier.restored(0.1);
    EXPECT_EQ(spans(calls, TimingTree::kNone), (Spans{{"barrier", 2}}));
    EXPECT_TRUE(spans(calls, top(calls, "barrier")).empty());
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
    EXPECT_EQ(probe.calls(), 0);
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
    EXPECT_EQ(adaptive.calls, 2);
    w = {0.011};
    phi = 0.99995;
    const Real decreased = adaptive.update(0.03, subproblem(0.0), probe, timing).mu;
    EXPECT_EQ(decreased, updated(0.03, 0.0));
    EXPECT_LT(decreased, 0.03);
    EXPECT_EQ(adapted(0.99995, 0.03), 0.03);
    EXPECT_EQ(adaptive.calls, 2);
    EXPECT_DOUBLE_EQ(adapted(0.9999, 0.03), 0.5 * 0.011);
    EXPECT_EQ(adaptive.mode(), Mode::Free);
    EXPECT_EQ(adaptive.calls, 3);
    EXPECT_EQ(probe.calls(), 0);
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
    const Index calls = adaptive.calls;
    EXPECT_LT(adapted(2.0, 0.1), 0.1);
    EXPECT_EQ(adaptive.mode(), Mode::Monotone);
    EXPECT_EQ(adaptive.calls, calls);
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
    const Index calls = adaptive.calls;
    EXPECT_EQ(adapted(0.25, 0.1), Tolerances::barrier_floor(kThreshold));
    EXPECT_EQ(adaptive.calls, calls);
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
    struct Case
    {
        Quadratic (*made)();
        Reals start;
    };
    const std::vector<Case> cases{{boxed, {0.5, 0.5}},
                                  {inequality, {0.0, 0.0}},
                                  {repeated, {0.5, 0.5}},
                                  {duplicated, {0.0, 0.0}},
                                  {loose, {0.5, 0.0}},
                                  {unused, {0.5, 0.0}},
                                  {[] { return ray(1.0); }, {1.0}}};
    for (const Case &item : cases)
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
