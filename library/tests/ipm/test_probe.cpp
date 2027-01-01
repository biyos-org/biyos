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
#include "ipm/kkt/augmented.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "ipm/utils/probe.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "quadratic.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::all_finite;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Boundary;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Lengths;
using biyos::ipm::measure;
using biyos::ipm::NewtonProbe;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refining;
using biyos::test::Bound;
using biyos::test::child;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::top;

using Reals = std::vector<Real>;

constexpr Real kNear = 1e-9;
constexpr Real kLoose = 1e-12;
constexpr Real kFirst = 0.1;
constexpr Real kSecond = 0.01;
constexpr Real kFar = 1.0;
constexpr Real kHalf = 0.5;
constexpr Real kLong = 1e3;

Quadratic sample()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity},
                                       {.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 2.0}, .quadratic = {1.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = 2.5, .upper = 2.5}},
        {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 1.0}}};
    return Quadratic({.linear = {1.0, 3.0}, .quadratic = {1.0, 0.0, 0.0, 1.0}}, variables, rows);
}

Iterate start(const Form &form, const Blocks &blocks)
{
    Iterate iterate(form.counts(), blocks.size());
    iterate.x = {1.0, 2.0};
    iterate.s = {0.5};
    iterate.w.assign(iterate.w.size(), 1.0);
    return iterate;
}

void expect_near(const Reals &found, const Reals &expected, Real near)
{
    ASSERT_EQ(found.size(), expected.size());
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_NEAR(found[i], expected[i], near) << i;
    }
}

void expect_near(const Iterate &found, const Iterate &expected, Real near)
{
    expect_near(found.x, expected.x, near);
    expect_near(found.s, expected.s, near);
    expect_near(found.lambda, expected.lambda, near);
    expect_near(found.w, expected.w, near);
}

class ProbeTest : public testing::Test
{
  protected:
    ProbeTest()
    {
        form.evaluate(iterate.x, values, timing);
        measure(form, blocks, values, iterate, 0.0, residuals, timing);
        step.prepare(blocks);
    }

    std::unique_ptr<Augmented> factored(Refining::Settings chosen)
    {
        auto kkt = std::make_unique<Augmented>(env->registry().make<Refining>("classic", lookup),
                                               chosen,
                                               Tolerances(lookup));
        kkt->prepare(form, blocks, *solver, timing);
        const Reals weights(iterate.lambda.size(), 0.0);
        form.hessian(iterate.x, 1.0, weights, hessian, timing);
        kkt->assemble(iterate, values, hessian, Fixed().first(kFirst, 0.0), {}, timing);
        kkt->factor(timing);
        return kkt;
    }

    NewtonProbe probe_of(Augmented &kkt, TimingTree &timed)
    {
        return {{kkt, step},
                {iterate, residuals},
                form.counts(),
                blocks.size(),
                {env->stream(), timed}};
    }

    Iterate solved(Augmented &kkt, Real mu)
    {
        Iterate direction(form.counts(), blocks.size());
        kkt.solve(residuals, mu, direction, timing);
        return direction;
    }

    std::unique_ptr<Env> env = biyos::test::linalg_env();
    Options options{*env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env->stream(), tree};
    Quadratic problem = sample();
    Form form = Form::build(problem, lookup, timing);
    Blocks blocks{form};
    Values values = form.values();
    Iterate iterate = start(form, blocks);
    Residuals residuals{form.counts(), blocks.size()};
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    std::unique_ptr<LinearSolver> solver = env->registry().select<LinearSolver>(lookup);
    Refining::Settings settings = biyos::linalg::settings_of(lookup);
    Boundary step;
};

}

TEST_F(ProbeTest, Solved)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    expect_near(probe.direction(kFirst), solved(*kkt, kFirst), 0.0);
    expect_near(probe.direction(kFirst), solved(*kkt, kFirst), 0.0);
    expect_near(probe.direction(kSecond), solved(*kkt, kSecond), 0.0);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}}));
}

TEST_F(ProbeTest, Far)
{
    settings.target = kLoose;
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    probe.direction(kFirst);
    probe.direction(kSecond);
    expect_near(probe.direction(kFar), solved(*kkt, kFar), kNear);
    expect_near(probe.direction(-kFar), solved(*kkt, -kFar), kNear);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}, {"refine", 2}}));
    const std::size_t refine = child(timed, top(timed, "refine"), "refine");
    EXPECT_EQ(spans(timed, refine), Spans{});
}

TEST_F(ProbeTest, Refined)
{
    settings.target = 0.0;
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    probe.direction(kFirst);
    probe.direction(kSecond);
    expect_near(probe.direction(kFar), solved(*kkt, kFar), kNear);
    const std::size_t refine = child(timed, top(timed, "refine"), "refine");
    ASSERT_NE(refine, TimingTree::kNone);
    EXPECT_NE(child(timed, refine, "solve"), TimingTree::kNone);
}

TEST_F(ProbeTest, Cleared)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    probe.direction(kFirst);
    probe.direction(kSecond);
    probe.direction(kFar);
    probe.clear();
    probe.direction(kSecond);
    probe.direction(kFar);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 4}, {"refine", 1}}));
}

TEST_F(ProbeTest, Zero)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    probe.direction(0.0);
    probe.direction(-0.0);
    EXPECT_TRUE(all_finite(probe.direction(kFirst)));
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}}));
}

TEST_F(ProbeTest, Spoiled)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    residuals.primal[0] = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_FALSE(all_finite(probe.direction(kFirst)));
    EXPECT_FALSE(all_finite(probe.direction(kSecond)));
    EXPECT_FALSE(all_finite(probe.direction(kFar)));
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}}));
}

TEST_F(ProbeTest, Trial)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    EXPECT_TRUE(probe.solves(kFirst));
    expect_near(probe.direction(kSecond), solved(*kkt, kSecond), 0.0);
    expect_near(probe.direction(kFirst), solved(*kkt, kFirst), 0.0);
    expect_near(probe.direction(kFar), solved(*kkt, kFar), kNear);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}, {"refine", 1}}));
}

TEST_F(ProbeTest, Untried)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    probe.solves(kFirst);
    probe.clear();
    probe.direction(kFirst);
    EXPECT_EQ(spans(timed, TimingTree::kNone), (Spans{{"solve", 2}}));
    residuals.primal[0] = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_FALSE(probe.solves(kSecond));
}

TEST_F(ProbeTest, Lengths)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    const Iterate &direction = probe.direction(kFirst);
    const Lengths found = probe.lengths(direction, Boundary::kFraction);
    const Lengths expected = step.lengths(iterate, direction, kSecond, timing);
    EXPECT_DOUBLE_EQ(found.primal, expected.primal);
    EXPECT_DOUBLE_EQ(found.dual, expected.dual);
}

TEST_F(ProbeTest, Fraction)
{
    const std::unique_ptr<Augmented> kkt = factored(settings);
    TimingTree timed;
    NewtonProbe probe = probe_of(*kkt, timed);
    Iterate direction = probe.direction(kFirst);
    for (Reals *part : {&direction.x, &direction.s, &direction.lambda, &direction.w})
    {
        for (Real &value : *part)
        {
            value *= kLong;
        }
    }
    const Lengths full = probe.lengths(direction, Boundary::kFraction);
    const Lengths half = probe.lengths(direction, kHalf);
    ASSERT_LT(full.primal, 1.0);
    ASSERT_LT(full.dual, 1.0);
    EXPECT_NEAR(half.primal, full.primal * kHalf / Boundary::kFraction, kLoose);
    EXPECT_NEAR(half.dual, full.dual * kHalf / Boundary::kFraction, kLoose);
}
