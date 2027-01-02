#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "failure.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/orthant.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/sparse/pattern.hpp"
#include "pair.hpp"
#include "problems.hpp"
#include "quadratic.hpp"
#include "spans.hpp"
#include "spy.hpp"
#include "wrapped.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::Index;
using biyos::kEpsilon;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Accuracy;
using biyos::ipm::apply;
using biyos::ipm::Augmented;
using biyos::ipm::Block;
using biyos::ipm::Blocks;
using biyos::ipm::Delta;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Kkt;
using biyos::ipm::measure;
using biyos::ipm::Newton;
using biyos::ipm::Problem;
using biyos::ipm::Residuals;
using biyos::ipm::select;
using biyos::ipm::Selection;
using biyos::ipm::Values;
using biyos::linalg::LinearSolver;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::linalg::Target;
using biyos::linalg::Tile;
using biyos::test::Bound;
using biyos::test::brick_name;
using biyos::test::distant;
using biyos::test::failure;
using biyos::test::inconsistent;
using biyos::test::linalg_env;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::registered;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::Spy;
using biyos::test::top;
using biyos::test::Wrapped;

using Reals = std::vector<Real>;
using Span = std::span<const Real>;

constexpr Real kMu = 0.1;
constexpr Real kSlack = 64.0;
constexpr Real kRounding = kSlack * kEpsilon;
constexpr Real kTarget = 1e-10;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Delta kDelta{.w = Fixed::kDelta, .c = 0.0};
constexpr Delta kShift{.w = 1e-4, .c = 1e-9};

Quadratic convex()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = 1.0, .upper = 1.0},
                                       {.lower = -kInfinity, .upper = 3.0}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 1.0, 1.0, 0.0}, .quadratic = {}},
         .bound = {.lower = 2.0, .upper = 2.0}},
        {.function = {.linear = {0.0, 1.0, 0.0, -1.0}, .quadratic = {}},
         .bound = {.lower = -1.0, .upper = 4.0}},
        {.function =
             {.linear = {1.0, 0.0, 0.0, 0.0},
              .quadratic =
                  {0.0, 0.0, 0.0, 0.0, 0.0, 2.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = -kInfinity, .upper = 4.0}}};
    const Reals
        quadratic{2.0, 1.0, 0.0, 0.0, 1.0, 3.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0};
    return {{.linear = {1.0, -2.0, 0.0, 0.5}, .quadratic = quadratic}, variables, rows};
}

class Equations
{
  public:
    explicit Equations(std::size_t size) : residual_(size), scale_(size) {}

    void add(std::size_t k, Real term)
    {
        residual_[k] += term;
        scale_[k] += std::abs(term);
    }

    void expect_small(Real level = kRounding) const
    {
        for (std::size_t k = 0; k < residual_.size(); ++k)
        {
            EXPECT_LE(std::abs(residual_[k]), level * scale_[k]) << "equation " << k;
        }
    }

  private:
    Reals residual_;
    Reals scale_;
};

struct Scene
{
    Scene(Problem &problem, const Lookup &lookup, Timing timing);

    Form form;
    Blocks blocks{form};
    Values values = form.values();
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    Iterate iterate{form.counts(), blocks.size()};
    Iterate direction{form.counts(), blocks.size()};
    Residuals residuals{form.counts(), blocks.size()};
};

Scene::Scene(Problem &problem, const Lookup &lookup, Timing timing)
    : form(Form::build(problem, lookup, timing))
{
    iterate.x = {0.5};
    form.evaluate(iterate.x, values, timing);
    form.hessian(iterate.x, 1.0, Reals(iterate.lambda.size()), hessian, timing);
    measure(form, blocks, values, iterate, kMu, residuals, timing);
}

void expect_inverted(const Scene &scene, const Iterate &right, Delta shift)
{
    const Iterate &found = scene.direction;
    ASSERT_EQ(found.x.size(), 1U);
    Equations equations(1 + found.lambda.size());
    equations.add(0, (scene.hessian[0] + shift.w) * found.x[0]);
    equations.add(0, -right.x[0]);
    for (std::size_t i = 0; i < found.lambda.size(); ++i)
    {
        const Real jacobian = scene.values.jacobian[i];
        equations.add(0, -jacobian * found.lambda[i]);
        equations.add(1 + i, -jacobian * found.x[0]);
        equations.add(1 + i, -shift.c * found.lambda[i]);
        equations.add(1 + i, -right.lambda[i]);
    }
    equations.expect_small();
}

void expect_shifted(const Scene &scene, Delta shift)
{
    const Iterate &direction = scene.direction;
    const std::size_t n = direction.x.size();
    ASSERT_EQ(n, 1U);
    Equations equations(n + direction.lambda.size());
    equations.add(0, (scene.hessian[0] + shift.w) * direction.x[0]);
    equations.add(0, scene.residuals.dual.x[0]);
    for (std::size_t i = 0; i < direction.lambda.size(); ++i)
    {
        const Real jacobian = scene.values.jacobian[i];
        equations.add(0, -jacobian * direction.lambda[i]);
        equations.add(n + i, jacobian * direction.x[0]);
        equations.add(n + i, shift.c * direction.lambda[i]);
        equations.add(n + i, scene.residuals.primal[i]);
    }
    equations.expect_small();
}

class Rough : public Wrapped
{
  public:
    using Wrapped::Wrapped;

  private:
    void do_solve(Part part, Tile<Real> panel, Timing timing) override
    {
        Wrapped::do_solve(part, panel, timing);
        panel.at(panel.rows() - 1, 0) += kEpsilon * panel.at(0, 0);
    }
};

class Lifted final : public Rough
{
  public:
    Lifted(std::unique_ptr<LinearSolver> inner, Index perturbed)
        : Rough(std::move(inner)), perturbed_(perturbed)
    {
    }

  private:
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override
    {
        Rough::do_factor(values, report, timing, deadline);
        report.perturbed = perturbed_;
        report.claim = Report::Claim::Perturbed;
    }

    Index perturbed_;
};

class KktTest : public testing::TestWithParam<std::string>
{
  protected:
    void SetUp() override
    {
        iterate.x = {0.7, 0.4, 1.5};
        iterate.s = {1.1, 1.2};
        iterate.lambda = {0.3, -0.2, -0.5};
        iterate.w.assign(iterate.w.size(), 0.6);
        evaluate();
    }

    void evaluate()
    {
        form.evaluate(iterate.x, values, timing);
        Reals weights(iterate.lambda.size());
        std::ranges::transform(iterate.lambda, weights.begin(), std::negate<>());
        form.hessian(iterate.x, 1.0, weights, hessian, timing);
        measure(form, blocks, values, iterate, kMu, residuals, timing);
    }

    void steepen()
    {
        iterate.x = {1e-6, 0.0, 1.5};
        iterate.s = {1.1, 4.0 - 1e-6};
        iterate.w = {1e6, 0.6, 0.6, 0.6, 0.6, 1e6};
        evaluate();
    }

    void resize()
    {
        iterate.w.resize(to_size(blocks.size()), 0.6);
        direction.w.resize(iterate.w.size());
        residuals = Residuals(form.counts(), blocks.size());
        evaluate();
    }

    Newton solved() { return solved(kkt, kDelta); }

    Newton solved(Kkt &system, Delta delta)
    {
        system.prepare(form, blocks, *solver, timing);
        system.assemble(iterate, values, hessian, delta, {}, timing);
        system.factor(timing);
        return system.solve(residuals, kMu, direction, timing);
    }

    Augmented refined(Refining::Settings settings)
    {
        return Augmented(env->registry().make<Refining>("classic", lookup),
                         settings,
                         Tolerances(lookup));
    }

    Newton stepped(Kkt &system, Scene &scene, Delta kept)
    {
        return stepped(system, scene, kShift, kept);
    }

    Newton stepped(Kkt &system, Scene &scene, Delta delta, Delta kept)
    {
        system.prepare(scene.form, scene.blocks, *solver, timing);
        system.assemble(scene.iterate, scene.values, scene.hessian, delta, kept, timing);
        system.factor(timing);
        return system.solve(scene.residuals, kMu, scene.direction, timing);
    }

    void expect_newton(Real shift = 0.0, Real level = kRounding) const;
    void expect_orthant() const;
    void expect_pair(Index k) const;

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    TimingTree tree;
    Timing timing{env->stream(), tree};
    Quadratic problem = convex();
    Form form = Form::build(problem, lookup, timing);
    Blocks blocks{form};
    Values values = form.values();
    Reals hessian = Reals(to_size(form.hessian_pattern().entries()));
    Iterate iterate{form.counts(), blocks.size()};
    Iterate direction{form.counts(), blocks.size()};
    Residuals residuals{form.counts(), blocks.size()};
    std::unique_ptr<LinearSolver> solver = env->registry().make<LinearSolver>(GetParam(), lookup);
    Augmented kkt{env->registry().make<Refining>("classic", lookup),
                  biyos::linalg::settings_of(lookup),
                  Tolerances(lookup)};
};

void KktTest::expect_newton(Real shift, Real level) const
{
    const std::size_t n = iterate.x.size();
    const std::size_t ns = iterate.s.size();
    Equations equations(n + ns + iterate.lambda.size());
    const Pattern &h = form.hessian_pattern();
    for (Index j = 0; j < h.size(); ++j)
    {
        for (std::size_t k = to_size(h.starts()[to_size(j)]);
             k < to_size(h.starts()[to_size(j) + 1]);
             ++k)
        {
            const std::size_t i = to_size(h.rows()[k]);
            equations.add(i, hessian[k] * direction.x[to_size(j)]);
            if (i != to_size(j))
            {
                equations.add(to_size(j), hessian[k] * direction.x[i]);
            }
        }
    }
    const biyos::linalg::Columns &jacobian = form.jacobian_pattern();
    for (Index j = 0; j < jacobian.width(); ++j)
    {
        for (std::size_t k = to_size(jacobian.starts()[to_size(j)]);
             k < to_size(jacobian.starts()[to_size(j) + 1]);
             ++k)
        {
            const std::size_t i = to_size(jacobian.rows()[k]);
            equations.add(to_size(j), -values.jacobian[k] * direction.lambda[i]);
            equations.add(n + ns + i, values.jacobian[k] * direction.x[to_size(j)]);
        }
    }
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < ns; ++k)
    {
        equations.add(n + k, direction.lambda[to_size(members[k])]);
        equations.add(n + ns + to_size(members[k]), -direction.s[k]);
    }
    for (Index b = 0; b < blocks.count(); ++b)
    {
        const Selection &selection = blocks.block(b).selection();
        const Span dw = blocks.slice(Span(direction.w), b);
        for (std::size_t k = 0; k < dw.size(); ++k)
        {
            equations.add(to_size(selection.columns[k]), -selection.signs[k] * dw[k]);
        }
    }
    for (std::size_t j = 0; j < n; ++j)
    {
        equations.add(j, shift * direction.x[j]);
        equations.add(j, residuals.dual.x[j]);
    }
    for (std::size_t k = 0; k < ns; ++k)
    {
        equations.add(n + k, shift * direction.s[k]);
        equations.add(n + k, residuals.dual.s[k]);
    }
    for (std::size_t i = 0; i < iterate.lambda.size(); ++i)
    {
        equations.add(n + ns + i, residuals.primal[i]);
    }
    equations.expect_small(level);
}

void KktTest::expect_orthant() const
{
    const Block &orthant = blocks.block(0);
    Reals u(to_size(orthant.size()));
    Reals du(u.size());
    select(orthant.selection(), iterate.x, iterate.s, u);
    apply(orthant.selection(), direction.x, direction.s, du);
    const Span w = blocks.slice(Span(iterate.w), 0);
    const Span dw = blocks.slice(Span(direction.w), 0);
    Equations equations(u.size());
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        equations.add(k, w[k] * du[k]);
        equations.add(k, u[k] * dw[k]);
        equations.add(k, u[k] * w[k]);
        equations.add(k, -kMu);
    }
    equations.expect_small();
}

void KktTest::expect_pair(Index k) const
{
    const Block &pair = blocks.block(k);
    Reals u(2);
    Reals du(2);
    Reals right(2);
    select(pair.selection(), iterate.x, iterate.s, u);
    apply(pair.selection(), direction.x, direction.s, du);
    const Span w = blocks.slice(Span(iterate.w), k);
    pair.right_side(u, w, kMu, right);
    const Span dw = blocks.slice(Span(direction.w), k);
    const Span gaps = blocks.slice(Span(residuals.gaps), k);
    EXPECT_EQ(gaps[0], u[0] * w[0] - kMu);
    EXPECT_EQ(gaps[1], u[1] * w[1] - 2.0 * kMu);
    const std::array<Real, 3> &sigma = Pair::kSigma;
    Equations equations(2);
    equations.add(0, sigma[0] * du[0] + sigma[1] * du[1]);
    equations.add(1, sigma[1] * du[0] + sigma[2] * du[1]);
    for (std::size_t j = 0; j < 2; ++j)
    {
        equations.add(j, dw[j]);
        equations.add(j, right[j]);
    }
    equations.expect_small();
}

}

TEST_P(KktTest, Inverted)
{
    constexpr Delta kStrong{.w = 1e-2, .c = 1e-2};
    Quadratic rows = inconsistent();
    Scene scene(rows, lookup, timing);
    stepped(kkt, scene, kStrong, {});
    std::ranges::fill(scene.direction.x, 0.5);
    std::ranges::fill(scene.direction.lambda, -2.0);
    const Iterate right = scene.direction;
    kkt.invert(scene.direction, timing);
    expect_inverted(scene, right, kStrong);
}

TEST_P(KktTest, Newton)
{
    ASSERT_EQ(blocks.size(), 6);
    iterate.w = {0.5, 1.2, 0.8, 2.0, 0.3, 0.9};
    evaluate();
    const Newton newton = solved();
    EXPECT_EQ(newton.delta.w, kDelta.w);
    EXPECT_EQ(newton.delta.c, kDelta.c);
    EXPECT_EQ(newton.inertia, kkt.expected());
    expect_newton();
    expect_orthant();
}

TEST_P(KktTest, Cleared)
{
    const Newton newton = solved(kkt, kShift);
    EXPECT_EQ(newton.delta.c, kShift.c);
    EXPECT_EQ(newton.refinement.value().steps, 0);
    expect_newton(kShift.w, Tolerances::half_digits(1.0));
    expect_orthant();
}

TEST_P(KktTest, Target)
{
    kkt.prepare(form, blocks, *solver, timing);
    kkt.assemble(iterate, values, hessian, kDelta, {}, timing);
    kkt.factor(timing);
    kkt.solve(residuals, 1.0, direction, timing);
    kkt.solve(residuals, kMu, direction, timing);
    expect_newton();
}

TEST_P(KktTest, Refined)
{
    Augmented system = refined({.target = kTarget, .ratio = 0.5, .cap = 10});
    const Refinement refinement = solved(system, {.w = 1e-4, .c = 0.0}).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    EXPECT_EQ(refinement.steps, 2);
    EXPECT_LE(refinement.backward.worst(), kTarget);
}

TEST_P(KktTest, Unrefined)
{
    Augmented system = refined({.target = kTarget, .ratio = 0.5, .cap = 0});
    const Refinement refinement = solved(system, kDelta).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Capped);
    EXPECT_EQ(refinement.steps, 0);
    EXPECT_LE(refinement.backward.worst(), kSlack * kDelta.w);
}

TEST_P(KktTest, Steep)
{
    steepen();
    const Refinement refinement = solved(kkt, kShift).refinement.value();
    EXPECT_GT(refinement.steps, 0);
    EXPECT_LE(refinement.backward.worst(), kTarget);
}

TEST_P(KktTest, Exact)
{
    const Refinement refinement = solved().refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    const Accuracy accuracy = kkt.take_accuracy();
    EXPECT_EQ(accuracy.backward, refinement.backward.worst());
    EXPECT_FALSE(accuracy.inexact);
}

TEST_P(KktTest, Inexact)
{
    Quadratic model = inconsistent();
    Scene scene(model, lookup, timing);
    const Refinement first = stepped(kkt, scene, {}).refinement.value();
    const Refinement second =
        kkt.refine(scene.residuals, kMu, scene.direction, timing).refinement.value();
    EXPECT_EQ(second.outcome, Refinement::Outcome::Stalled);
    const Real worst = (std::max)(first.backward.worst(), second.backward.worst());
    const Accuracy accuracy = kkt.take_accuracy();
    EXPECT_EQ(accuracy.backward, worst);
    EXPECT_TRUE(accuracy.inexact);
    const Accuracy taken = kkt.take_accuracy();
    EXPECT_EQ(taken.backward, 0.0);
    EXPECT_FALSE(taken.inexact);
    kkt.refine(scene.residuals, kMu, scene.direction, timing);
    EXPECT_TRUE(kkt.take_accuracy().inexact);
}

TEST_P(KktTest, Inconsistent)
{
    Quadratic model = inconsistent();
    Scene scene(model, lookup, timing);
    const Refinement refinement = stepped(kkt, scene, {}).refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Stalled);
    EXPECT_GT(refinement.backward.worst(), kTarget);
}

TEST_P(KktTest, Kept)
{
    Quadratic model = inconsistent();
    Scene scene(model, lookup, timing);
    const Newton newton = stepped(kkt, scene, kShift);
    EXPECT_EQ(newton.delta.w, kShift.w);
    EXPECT_EQ(newton.delta.c, kShift.c);
    const Refinement refinement = newton.refinement.value();
    EXPECT_EQ(refinement.outcome, Refinement::Outcome::Converged);
    EXPECT_LE(refinement.backward.worst(), kTarget);
    expect_shifted(scene, kShift);
}

TEST_P(KktTest, Distant)
{
    solver = std::make_unique<Rough>(std::move(solver));
    Quadratic model = distant();
    Scene scene(model, lookup, timing);
    stepped(kkt, scene, {}, {});
    Reals gap(1);
    select(scene.blocks.block(0).selection(), scene.iterate.x, scene.iterate.s, gap);
    EXPECT_GT(gap[0], 1e299);
    EXPECT_GT(std::abs(scene.direction.x[0]), 1.0);
    EXPECT_DOUBLE_EQ(scene.direction.lambda[0], -kMu / gap[0]);
}

TEST_P(KktTest, Shifted)
{
    Augmented system = refined({.target = kTarget, .ratio = 0.5, .cap = 0});
    Quadratic model = distant();
    Scene scene(model, lookup, timing);
    stepped(system, scene, kShift, {});
    const Iterate &step = scene.direction;
    EXPECT_GT(std::abs(step.s[0]), 0.5);
    EXPECT_DOUBLE_EQ(step.lambda[0], -kShift.w * step.s[0]);
}

TEST_P(KktTest, Lifted)
{
    solver = std::make_unique<Lifted>(std::move(solver), 1);
    Quadratic model = distant();
    Scene scene(model, lookup, timing);
    stepped(kkt, scene, {}, {});
    EXPECT_GT(std::abs(scene.direction.lambda[0]), kEpsilon);
}

TEST_P(KktTest, Unlifted)
{
    solver = std::make_unique<Lifted>(std::move(solver), 0);
    Quadratic model = distant();
    Scene scene(model, lookup, timing);
    stepped(kkt, scene, {}, {});
    EXPECT_LT(std::abs(scene.direction.lambda[0]), kEpsilon);
}

TEST_P(KktTest, Factored)
{
    Quadratic model = inconsistent();
    Scene scene(model, lookup, timing);
    Spy spy;
    kkt.prepare(scene.form, scene.blocks, spy, timing);
    kkt.assemble(scene.iterate, scene.values, scene.hessian, kShift, {}, timing);
    kkt.factor(timing);
    const Reals unshifted = spy.values;
    kkt.assemble(scene.iterate, scene.values, scene.hessian, kShift, kShift, timing);
    kkt.factor(timing);
    EXPECT_EQ(spy.values, unshifted);
}

TEST_P(KktTest, Overflow)
{
    residuals.primal[0] = kInfinity;
    EXPECT_FALSE(solved().refinement.has_value());
}

TEST_P(KktTest, Infinite)
{
    const std::size_t variable = 0;
    const std::size_t slack = 3;
    solved();
    for (const Real bad : {kInfinity, kNan})
    {
        for (const std::size_t k : {variable, slack})
        {
            SCOPED_TRACE(k);
            const Reals kept = iterate.w;
            iterate.w[k] = bad;
            EXPECT_FALSE(kkt.assemble(iterate, values, hessian, kDelta, {}, timing));
            iterate.w = kept;
        }
        const Reals kept = hessian;
        hessian[0] = bad;
        EXPECT_FALSE(kkt.assemble(iterate, values, hessian, kDelta, {}, timing));
        hessian = kept;
    }
    EXPECT_EQ(failure([&] { kkt.solve(residuals, kMu, direction, timing); }),
              "internal error: kkt: solve before factor");
}

TEST_P(KktTest, Hints)
{
    Spy spy;
    kkt.prepare(form, blocks, spy, timing);
    EXPECT_EQ(spy.signs, (std::vector<std::int8_t>{1, 1, 1, 1, 1, -1, -1, -1}));
    EXPECT_TRUE(spy.refined);
    EXPECT_EQ(spy.aimed(), Target::Factored);
}

TEST_P(KktTest, Unhinted)
{
    Spy spy;
    Augmented capped = refined({.target = kTarget, .ratio = 0.5, .cap = 0});
    capped.prepare(form, blocks, spy, timing);
    EXPECT_FALSE(spy.refined);
    Augmented plain(env->registry().make<Refining>("none", lookup),
                    biyos::linalg::settings_of(lookup),
                    Tolerances(lookup));
    plain.prepare(form, blocks, spy, timing);
    EXPECT_FALSE(spy.refined);
}

TEST_P(KktTest, Aimed)
{
    Spy spy;
    kkt.prepare(form, blocks, spy, timing);
    for (const Delta kept : {kDelta, Delta{}, kDelta})
    {
        ASSERT_TRUE(kkt.assemble(iterate, values, hessian, kDelta, kept, timing));
        EXPECT_EQ(spy.aimed(), kept.w > 0.0 ? Target::Factored : Target::Other);
    }
}

TEST_P(KktTest, Alone)
{
    Spy spy;
    kkt.prepare(form, blocks, spy, timing);
    for (const Delta kept : {kDelta, Delta{}})
    {
        ASSERT_TRUE(kkt.assemble(iterate, values, hessian, kDelta, kept, timing));
        kkt.factor(timing);
        const Target told = spy.aimed();
        spy.solves.clear();
        kkt.invert(direction, timing);
        EXPECT_EQ(spy.solves, (std::vector<Target>{Target::Other}));
        EXPECT_EQ(spy.served, 0);
        EXPECT_EQ(spy.aimed(), told);
    }
}

TEST_P(KktTest, Recalled)
{
    Spy spy;
    kkt.prepare(form, blocks, spy, timing);
    ASSERT_TRUE(kkt.assemble(iterate, values, hessian, kDelta, {}, timing));
    kkt.factor(timing);
    kkt.remember();
    kkt.solve(residuals, kMu, direction, timing);
    EXPECT_GT(spy.served, 0);
    kkt.recall();
    EXPECT_EQ(spy.served, 0);
    EXPECT_EQ(kkt.take_accuracy().backward, 0.0);
    EXPECT_FALSE(kkt.take_accuracy().inexact);
}

TEST_P(KktTest, Expected)
{
    kkt.prepare(form, blocks, *solver, timing);
    EXPECT_EQ(kkt.expected(), (biyos::linalg::Inertia{.positive = 5, .negative = 3, .zero = 0}));
}

TEST_P(KktTest, Indefinite)
{
    EXPECT_FALSE(kkt.definite());
}

TEST_P(KktTest, Analysis)
{
    resize();
    kkt.prepare(form, blocks, *solver, timing);
    for (const Real mu : {1.0, 0.1, 0.01})
    {
        kkt.assemble(iterate, values, hessian, kDelta, {}, timing);
        kkt.factor(timing);
        kkt.solve(residuals, mu, direction, timing);
    }
    EXPECT_EQ(spans(tree, top(tree, "prepare")), (Spans{{"analyse", 1}}));
    EXPECT_TRUE(spans(tree, top(tree, "assemble")).empty());
    EXPECT_EQ(tree.nodes()[top(tree, "factor")].count, 3);
}

TEST_P(KktTest, Block)
{
    blocks.add(std::make_unique<Pair>(std::vector<Index>{1, 4}, Reals{1.0, -1.0}));
    resize();
    solved();
    expect_newton();
    expect_orthant();
    expect_pair(1);
}

TEST_P(KktTest, Reversed)
{
    blocks.add(std::make_unique<Pair>(std::vector<Index>{4, 1}, Reals{1.0, -1.0}));
    resize();
    solved();
    expect_newton();
    expect_pair(1);
}

TEST_P(KktTest, Prepared)
{
    kkt.prepare(form, blocks, *solver, timing);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{1, 4}, Reals{1.0, -1.0}));
    resize();
    solved();
    expect_newton();
    expect_pair(1);
}

TEST_P(KktTest, Folded)
{
    blocks.add(std::make_unique<Pair>(std::vector<Index>{1, 1}, Reals{1.0, -1.0}));
    resize();
    solved();
    expect_newton();
    expect_pair(1);
}

TEST_P(KktTest, Timing)
{
    blocks.add(std::make_unique<Pair>(std::vector<Index>{1, 4}, Reals{1.0, -1.0}));
    resize();
    TimingTree timings;
    const Timing timed{env->stream(), timings};
    kkt.prepare(form, blocks, *solver, timed);
    for (int k = 0; k < 2; ++k)
    {
        kkt.assemble(iterate, values, hessian, kDelta, {}, timed);
        kkt.factor(timed);
        kkt.solve(residuals, kMu, direction, timed);
    }
    EXPECT_EQ(spans(timings, TimingTree::kNone),
              (Spans{{"prepare", 1}, {"assemble", 2}, {"factor", 2}, {"solve", 2}}));
    EXPECT_EQ(spans(timings, top(timings, "prepare")), (Spans{{"analyse", 1}}));
    EXPECT_TRUE(spans(timings, top(timings, "assemble")).empty());
    for (const auto &[name, count] : spans(timings, top(timings, "solve")))
    {
        EXPECT_TRUE(name == "solve" || name == "refine") << name;
    }
}

TEST_P(KktTest, Unprepared)
{
    EXPECT_EQ(failure([&] { kkt.assemble(iterate, values, hessian, {}, {}, timing); }),
              "internal error: kkt: assemble before prepare");
    EXPECT_EQ(failure([&] { kkt.factor(timing); }), "internal error: kkt: factor before prepare");
    EXPECT_EQ(failure([&] { kkt.solve(residuals, kMu, direction, timing); }),
              "internal error: kkt: solve before prepare");
}

TEST_P(KktTest, Unfactored)
{
    kkt.prepare(form, blocks, *solver, timing);
    EXPECT_EQ(failure([&] { kkt.factor(timing); }),
              "internal error: kkt: factor before a finite assemble");
    kkt.assemble(iterate, values, hessian, kDelta, {}, timing);
    EXPECT_EQ(failure([&] { kkt.solve(residuals, kMu, direction, timing); }),
              "internal error: kkt: solve before factor");
}

INSTANTIATE_TEST_SUITE_P(Solvers,
                         KktTest,
                         testing::ValuesIn(registered<LinearSolver, linalg_env>()),
                         brick_name);
