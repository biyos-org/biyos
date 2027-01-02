#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Corrected;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::Line;
using biyos::ipm::measure;
using biyos::ipm::Measures;
using biyos::ipm::Methods;
using biyos::ipm::Residuals;
using biyos::ipm::Slope;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refining;
using biyos::test::Bound;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;
using biyos::test::Spans;
using biyos::test::spans;

using Reals = std::vector<Real>;

constexpr Real kStep = 1e-6;
constexpr Real kNear = 1e-6;
constexpr Real kAlpha = 0.5;
constexpr Real kMu = 0.1;
constexpr Real kHuge = 1e300;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

Quadratic sample(Reals objective)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 2.0}, .quadratic = {1.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = 2.5, .upper = 2.5}},
        {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return Quadratic({.linear = std::move(objective), .quadratic = {1.0, 0.0, 0.0, 1.0}},
                     variables,
                     rows);
}

Iterate start(const Form &form, const Blocks &blocks)
{
    Iterate iterate(form.counts(), blocks.size());
    iterate.x = {1.0, 2.0};
    iterate.s = {0.5};
    iterate.w.assign(iterate.w.size(), 1.0);
    return iterate;
}

Iterate along(const Form &form, const Blocks &blocks)
{
    Iterate direction(form.counts(), blocks.size());
    direction.x = {0.5, -0.5};
    direction.s = {0.25};
    return direction;
}

Real barrier_noise(const Blocks &blocks, const Iterate &iterate)
{
    Reals u(to_size(blocks.size()));
    blocks.select(iterate.x, iterate.s, u);
    return Tolerances::roundoff(kMu * blocks.magnitude(u));
}

struct Scene
{
    Scene(Form &form,
          const Blocks &blocks,
          const Violation &violation,
          const Tolerances &tolerances,
          Iterate at,
          Iterate towards,
          Methods methods,
          Timing timing)
        : values(form.values()), iterate(std::move(at)), direction(std::move(towards)),
          residuals(form.counts(), blocks.size()), line(form,
                                                        blocks,
                                                        violation,
                                                        tolerances,
                                                        {values, iterate, direction, residuals},
                                                        methods,
                                                        timing)
    {
        form.evaluate(iterate.x, values, timing);
        measure(form, blocks, values, iterate, 0.0, residuals, timing);
    }

    Values values;
    Iterate iterate;
    Iterate direction;
    Residuals residuals;
    Line line;
};

struct Flat
{
    Flat(const Options &options, Methods methods, Timing timing)
        : form(Form::build(shaped, Lookup(options), timing)), blocks(form),
          violation(form, Tolerances(Lookup(options))), scene(form,
                                                              blocks,
                                                              violation,
                                                              Tolerances(Lookup(options)),
                                                              zero(),
                                                              zero(),
                                                              methods,
                                                              timing)
    {
    }

    Iterate zero() const { return {form.counts(), blocks.size()}; }

    Shaped shaped;
    Form form;
    Blocks blocks;
    Violation violation;
    Scene scene;
};

void expect_overflow(const Measures &measures)
{
    EXPECT_EQ(measures.theta, kInfinity);
    EXPECT_EQ(measures.objective, kInfinity);
    EXPECT_EQ(measures.barrier, kInfinity);
}

void expect_near(const Reals &found, const Reals &expected)
{
    ASSERT_EQ(found.size(), expected.size());
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_NEAR(found[i], expected[i], kNear) << i;
    }
}

void expect_near(const Iterate &found, const Iterate &expected)
{
    expect_near(found.x, expected.x);
    expect_near(found.s, expected.s);
    expect_near(found.lambda, expected.lambda);
    expect_near(found.w, expected.w);
}

class LineTest : public testing::Test
{
  protected:
    LineTest()
    {
        kkt.prepare(form, blocks, *solver, timing);
        step.prepare(blocks);
    }

    void factor()
    {
        const Reals weights(scene.iterate.lambda.size(), 0.0);
        form.hessian(scene.iterate.x, 1.0, weights, hessian, timing);
        kkt.assemble(scene.iterate, scene.values, hessian, Fixed().first(kMu, 0.0), {}, timing);
        kkt.factor(timing);
    }

    Scene at(Iterate iterate, Timing timed)
    {
        return {form,
                blocks,
                violation,
                tolerances,
                std::move(iterate),
                along(form, blocks),
                methods,
                timed};
    }

    Iterate moved(const Iterate &direction, Real alpha)
    {
        Iterate iterate = start(form, blocks);
        move(iterate, direction, {.primal = alpha, .rows = alpha, .bounds = 0.0});
        return iterate;
    }

    Real climb(const Iterate &direction)
    {
        Scene ahead = at(moved(direction, kStep), timing);
        Scene behind = at(moved(direction, -kStep), timing);
        return (ahead.line.current(kMu).theta - behind.line.current(kMu).theta) / (2.0 * kStep);
    }

    Line timed_line(TimingTree &timed)
    {
        return {form,
                blocks,
                violation,
                tolerances,
                {scene.values, scene.iterate, scene.direction, scene.residuals},
                methods,
                {env->stream(), timed}};
    }

    Iterate solved(const Residuals &right)
    {
        Iterate direction(form.counts(), blocks.size());
        kkt.solve(right, kMu, direction, timing);
        return direction;
    }

    std::unique_ptr<Env> env = biyos::test::linalg_env();
    Options options{*env};
    TimingTree tree;
    Timing timing{env->stream(), tree};
    Quadratic problem = sample({1.0, 3.0});
    Form form = Form::build(problem, Lookup(options), timing);
    Blocks blocks{form};
    Tolerances tolerances{Lookup(options)};
    Violation violation{form, tolerances};
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(Lookup(options));
    Augmented kkt{env->registry().make<Refining>("classic", Lookup(options)),
                  biyos::linalg::settings_of(Lookup(options)),
                  Tolerances(Lookup(options))};
    Boundary step;
    Methods methods{kkt, step};
    Scene scene = at(start(form, blocks), timing);
};

}

TEST_F(LineTest, Current)
{
    const Measures current = scene.line.current(kMu);
    EXPECT_DOUBLE_EQ(current.theta, 3.0 / violation.weights()[0] + 1.5 / violation.weights()[1]);
    EXPECT_DOUBLE_EQ(current.objective, 9.5);
}

TEST_F(LineTest, Price)
{
    scene.iterate.lambda = {-2.0, 0.5};
    const Real first = 2.0 * violation.weights()[0];
    const Real second = 0.5 * violation.weights()[1];
    EXPECT_DOUBLE_EQ(scene.line.price(), (std::max)(first, second));
}

TEST_F(LineTest, Noise)
{
    TimingTree timed;
    Line line = timed_line(timed);
    const Measures current = line.current(kMu);
    Reals magnitudes(scene.residuals.primal.size());
    const Real theta = violation.noise(form, scene.values, scene.iterate, magnitudes);
    const Real barrier = barrier_noise(blocks, scene.iterate);
    EXPECT_GT(barrier, 0.0);
    EXPECT_EQ(current.noise.theta, theta);
    EXPECT_DOUBLE_EQ(current.noise.phi, tolerances.noise(21.5) + barrier);
    const Measures trial = line.at(kAlpha);
    EXPECT_EQ(trial.noise.theta, theta);
    EXPECT_EQ(trial.noise.phi, current.noise.phi);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"noise", 1}, {"evaluate", 1}}));
}

TEST_F(LineTest, Signs)
{
    Quadratic downhill = sample({-1.0, -3.0});
    Form built = Form::build(downhill, Lookup(options), timing);
    Blocks own{built};
    const Violation measured{built, tolerances};
    Scene there{built,
                own,
                measured,
                tolerances,
                start(built, own),
                along(built, own),
                methods,
                timing};
    const Measures current = there.line.current(kMu);
    const Real barrier = barrier_noise(own, there.iterate);
    EXPECT_DOUBLE_EQ(current.objective, -4.5);
    EXPECT_DOUBLE_EQ(current.noise.phi, tolerances.noise(6.5) + barrier);
}

TEST_F(LineTest, Machine)
{
    options.set_double(Option::FdNoise, 1e-6);
    const Tolerances coarse{Lookup(options)};
    Scene there{form,
                blocks,
                violation,
                coarse,
                start(form, blocks),
                along(form, blocks),
                methods,
                timing};
    const Real barrier = barrier_noise(blocks, there.iterate);
    EXPECT_DOUBLE_EQ(there.line.current(kMu).noise.phi, coarse.noise(21.5) + barrier);
}

TEST_F(LineTest, Moved)
{
    Scene there = at(moved(scene.direction, 0.5), timing);
    TimingTree timed;
    Line line = timed_line(timed);
    const Measures trial = line.at(0.5);
    const Measures expected = there.line.current(kMu);
    EXPECT_DOUBLE_EQ(trial.theta, expected.theta);
    EXPECT_DOUBLE_EQ(trial.objective, expected.objective);
    EXPECT_DOUBLE_EQ(trial.barrier, expected.barrier);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 1}}));
}

TEST_F(LineTest, Measured)
{
    const Iterate there = moved(scene.direction, 0.5);
    TimingTree timed;
    Line line = timed_line(timed);
    const Measures found = line.measure(there.x, there.s);
    const Measures expected = scene.line.at(0.5);
    EXPECT_DOUBLE_EQ(found.theta, expected.theta);
    EXPECT_DOUBLE_EQ(found.objective, expected.objective);
    EXPECT_DOUBLE_EQ(found.barrier, expected.barrier);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 1}}));
}

TEST_F(LineTest, Lagrangian)
{
    scene.iterate.lambda = {-2.0, 0.5};
    const Measures now = scene.line.current(kMu);
    const Measures found = scene.line.lagrangian();
    const Reals &missed = scene.residuals.primal;
    EXPECT_DOUBLE_EQ(found.objective, now.objective + 2.0 * missed[0] - 0.5 * missed[1]);
    EXPECT_DOUBLE_EQ(found.barrier, now.barrier);
    EXPECT_DOUBLE_EQ(found.noise.phi, now.noise.phi + scene.line.price() * now.noise.theta);
    EXPECT_GT(found.noise.phi, now.noise.phi);
}

TEST_F(LineTest, Unmoved)
{
    Iterate direction = along(form, blocks);
    direction.s = {1.0};
    Scene there{form,
                blocks,
                violation,
                tolerances,
                start(form, blocks),
                std::move(direction),
                methods,
                timing};
    EXPECT_DOUBLE_EQ(there.line.unmoved(), 0.5 * kEpsilon);
    EXPECT_DOUBLE_EQ(scene.line.unmoved(), 2.0 * kEpsilon);
}

TEST_F(LineTest, Slope)
{
    const Slope slope = scene.line.slope();
    const Measures ahead = scene.line.at(kStep);
    const Measures behind = scene.line.at(-kStep);
    const Real rise = climb(scene.direction);
    EXPECT_NEAR(slope.theta, rise, kNear * std::abs(rise));
    EXPECT_NEAR(slope.objective, (ahead.objective - behind.objective) / (2.0 * kStep), kNear);
    EXPECT_NEAR(slope.barrier, (ahead.barrier - behind.barrier) / (2.0 * kStep), kNear);
    EXPECT_DOUBLE_EQ(slope.objective, -1.5);
}

TEST_F(LineTest, Arc)
{
    factor();
    const Real theta = scene.line.current(kMu).theta;
    const Corrected whole = scene.line.arc(scene.direction, kAlpha, kMu);
    const Iterate move = scene.line.correction();
    const Corrected half = scene.line.arc(scene.direction, 0.5 * kAlpha, kMu);
    EXPECT_EQ(whole.lengths.primal, 1.0);
    EXPECT_EQ(half.lengths.primal, 1.0);
    EXPECT_LT(std::abs(half.measures.theta - theta), 0.3 * std::abs(whole.measures.theta - theta));
    EXPECT_LT(std::abs(whole.measures.theta - theta),
              0.5 * std::abs(scene.line.at(kAlpha).theta - theta));
    const Scene there = at(moved(move, 1.0), timing);
    EXPECT_DOUBLE_EQ(there.values.objective, whole.measures.objective);
}

TEST_F(LineTest, Blocked)
{
    factor();
    Iterate far = along(form, blocks);
    far.x = {0.0, -10.0};
    const Corrected point = scene.line.arc(far, 1.0, kMu);
    EXPECT_LT(point.lengths.primal, 1.0);
    EXPECT_TRUE(std::isfinite(point.measures.barrier));
}

TEST_F(LineTest, Corrected)
{
    factor();
    scene.line.at(kAlpha);
    const Scene trial = at(moved(scene.direction, kAlpha), timing);
    Residuals right = scene.residuals;
    for (std::size_t i = 0; i < right.primal.size(); ++i)
    {
        right.primal[i] = kAlpha * scene.residuals.primal[i] + trial.residuals.primal[i];
    }
    const Iterate first = solved(right);
    TimingTree timed;
    Line line = timed_line(timed);
    line.at(kAlpha);
    const Corrected corrected = line.correct(kAlpha, kMu);
    expect_near(line.correction(), first);
    const Lengths lengths = step.lengths(scene.iterate, first, kMu, timing);
    EXPECT_DOUBLE_EQ(corrected.lengths.primal, lengths.primal);
    EXPECT_DOUBLE_EQ(corrected.lengths.dual, lengths.dual);
    Scene there = at(moved(first, lengths.primal), timing);
    const Measures expected = there.line.current(kMu);
    EXPECT_DOUBLE_EQ(corrected.measures.theta, expected.theta);
    EXPECT_DOUBLE_EQ(corrected.measures.objective, expected.objective);
    EXPECT_DOUBLE_EQ(corrected.measures.barrier, expected.barrier);
    EXPECT_NEAR(corrected.slope, climb(first), kNear * std::abs(corrected.slope));
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 2}, {"solve", 1}, {"step", 1}}));
}

TEST_F(LineTest, Chained)
{
    factor();
    scene.line.at(kAlpha);
    const Corrected corrected = scene.line.correct(kAlpha, kMu);
    const Iterate first = scene.line.correction();
    const Real soc = corrected.lengths.primal;
    const Scene trial = at(moved(scene.direction, kAlpha), timing);
    const Scene there = at(moved(first, soc), timing);
    Residuals right = scene.residuals;
    for (std::size_t i = 0; i < right.primal.size(); ++i)
    {
        right.primal[i] = soc * kAlpha * scene.residuals.primal[i] +
                          soc * trial.residuals.primal[i] + there.residuals.primal[i];
    }
    scene.line.correct(soc, kMu);
    expect_near(scene.line.correction(), solved(right));
    scene.line.at(kAlpha);
    scene.line.correct(kAlpha, kMu);
    expect_near(scene.line.correction(), first);
}

TEST_F(LineTest, Unsolved)
{
    factor();
    TimingTree timed;
    Line line = timed_line(timed);
    line.at(kHuge);
    const Corrected corrected = line.correct(kAlpha, kMu);
    EXPECT_TRUE(std::isnan(corrected.measures.theta));
    EXPECT_EQ(corrected.lengths.primal, 0.0);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"evaluate", 1}, {"solve", 1}}));
}

TEST_F(LineTest, Nonfinite)
{
    Flat flat(options, methods, timing);
    const Reals x{0.5};
    const Reals s(flat.scene.iterate.s.size(), 0.5);
    flat.shaped.trial_value = kInfinity;
    expect_overflow(flat.scene.line.measure(x, s));
    flat.shaped.trial_value = 0.0;
    flat.shaped.trial_row = kNan;
    expect_overflow(flat.scene.line.measure(x, s));
    flat.shaped.trial_row = 0.5;
    const Measures finite = flat.scene.line.measure(x, s);
    EXPECT_TRUE(std::isfinite(finite.theta));
    EXPECT_TRUE(std::isfinite(finite.objective));
    EXPECT_TRUE(std::isfinite(finite.barrier));
    EXPECT_EQ(flat.scene.line.nonfinite(), 2);
}
