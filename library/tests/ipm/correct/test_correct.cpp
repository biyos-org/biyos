#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/kkt/augmented.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::Tolerances;
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Correction;
using biyos::ipm::Delta;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Inertial;
using biyos::ipm::Iterate;
using biyos::ipm::measure;
using biyos::ipm::Newton;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::linalg::Inertia;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refinement;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::test::Bound;
using biyos::test::brick_name;
using biyos::test::failure;
using biyos::test::inconsistent;
using biyos::test::linalg_env;
using biyos::test::Quadratic;
using biyos::test::registered;
using biyos::test::Row;

using Reals = std::vector<Real>;
using Deltas = std::vector<Delta>;

constexpr Real kMu = 0.1;
constexpr Real kPinned = 1e9;
constexpr Real kAgreement = 1e-10;
constexpr int kSearches = 60;
const Inertia kExpected{.positive = 2, .negative = 1, .zero = 0};

Quadratic curved(Real curvature)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0, 0.0}, .quadratic = {curvature, 0.0, 0.0, curvature}}, variables, rows};
}

Quadratic repeated(Real curvature, std::size_t copies)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows(copies,
                                {.function = {.linear = {1.0, 1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}});
    const Reals quadratic{curvature, 0.0, 0.0, 0.0, curvature, 0.0, 0.0, 0.0, 0.0};
    return {{.linear = {1.0, 0.0, 0.0}, .quadratic = quadratic}, variables, rows};
}

Quadratic deficient(Real curvature)
{
    return repeated(curvature, 2);
}

Quadratic detached(Real curvature)
{
    return repeated(curvature, 1);
}

Quadratic pinned()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0}, .quadratic = {0.0}}, variables, rows};
}

class System
{
  public:
    System(Quadratic &problem,
           Env &env,
           const Lookup &lookup,
           const std::string &solver,
           Real multiplier);

    const Report &factor(Delta delta, Delta kept);
    Newton solve();

    TimingTree tree;
    Timing timing;
    Form form;
    Blocks blocks;
    Values values;
    Iterate iterate;
    Iterate direction;
    Residuals residuals;
    Reals hessian;
    std::unique_ptr<LinearSolver> solver;
    Augmented kkt;
};

System::System(Quadratic &problem,
               Env &env,
               const Lookup &lookup,
               const std::string &name,
               Real multiplier)
    : timing{env.stream(), tree}, form(Form::build(problem, lookup, timing)), blocks(form),
      values(form.values()), iterate(form.counts(), blocks.size()),
      direction(form.counts(), blocks.size()), residuals(form.counts(), blocks.size()),
      hessian(to_size(form.hessian_pattern().entries())),
      solver(env.registry().make<LinearSolver>(name, lookup)),
      kkt(env.registry().make<Refining>("classic", lookup),
          biyos::linalg::settings_of(lookup),
          Tolerances(lookup))
{
    iterate.x.assign(iterate.x.size(), 0.5);
    iterate.w.assign(iterate.w.size(), multiplier);
    form.evaluate(iterate.x, values, timing);
    form.hessian(iterate.x, 1.0, Reals(iterate.lambda.size()), hessian, timing);
    measure(form, blocks, values, iterate, kMu, residuals, timing);
    kkt.prepare(form, blocks, *solver, timing);
}

const Report &System::factor(Delta delta, Delta kept)
{
    kkt.assemble(iterate, values, hessian, delta, kept, timing);
    return kkt.factor(timing);
}

Newton System::solve()
{
    return kkt.solve(residuals, kMu, direction, timing);
}

class CorrectionTest : public testing::TestWithParam<std::string>
{
  protected:
    Deltas corrected(Correction &correction, Quadratic &&problem, Real multiplier = 1.0)
    {
        system = std::make_unique<System>(problem, *env, lookup, GetParam(), multiplier);
        correction.prepare(system->solver->capabilities(), system->kkt.definite());
        expected = system->kkt.expected();
        Deltas trials{correction.first(kMu, 0.0)};
        report = system->factor(trials.back(), correction.retained(trials.back()));
        while (!correction.accepts(report, expected))
        {
            const std::optional<Delta> retried = correction.retry(report, expected, kMu);
            if (!retried)
            {
                break;
            }
            trials.push_back(*retried);
            report = system->factor(*retried, correction.retained(*retried));
        }
        return trials;
    }

    Refinement refined(Correction &correction)
    {
        corrected(correction, inconsistent());
        EXPECT_EQ(report.inertia, expected);
        return system->solve().refinement.value();
    }

    Real stepped(Correction &correction)
    {
        corrected(correction, pinned(), kPinned);
        EXPECT_EQ(report.inertia, expected);
        system->solve();
        return system->direction.lambda.front();
    }

    Inertia factored(Quadratic &&problem)
    {
        corrected(fixed, std::move(problem));
        return report.inertia;
    }

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    Fixed fixed;
    Inertial inertial;
    Inertia expected{};
    Report report{};
    std::unique_ptr<System> system;
};

}

TEST_P(CorrectionTest, First)
{
    EXPECT_EQ(fixed.first(kMu, 0.0).w, Fixed::kDelta);
    EXPECT_EQ(fixed.first(kMu, 0.0).c, 0.0);
}

TEST_P(CorrectionTest, Convex)
{
    EXPECT_EQ(factored(curved(2.0)), (Inertia{.positive = 2, .negative = 1, .zero = 0}));
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Deficient)
{
    EXPECT_EQ(factored(deficient(2.0)), (Inertia{.positive = 3, .negative = 2, .zero = 0}));
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Nonconvex)
{
    EXPECT_EQ(factored(curved(-6.0)), (Inertia{.positive = 1, .negative = 2, .zero = 0}));
    EXPECT_NE(report.inertia, expected);
    EXPECT_FALSE(fixed.retry(report, expected, kMu).has_value());
}

TEST_P(CorrectionTest, Retained)
{
    const Delta delta{.w = 3e-4, .c = 2e-9};
    const Delta bias{.w = Fixed::kDelta, .c = Fixed::kDelta};
    EXPECT_EQ(fixed.retained(bias).w, 0.0);
    EXPECT_EQ(fixed.retained(bias).c, 0.0);
    EXPECT_EQ(fixed.retained({}).w, 0.0);
    EXPECT_EQ(fixed.retained(delta).w, delta.w - Fixed::kDelta);
    EXPECT_EQ(fixed.retained(delta).c, 0.0);
    EXPECT_EQ(inertial.retained(delta).w, 0.0);
    EXPECT_EQ(inertial.retained(delta).c, 0.0);
}

TEST_P(CorrectionTest, Undamped)
{
    const Real exact = stepped(inertial);
    EXPECT_NEAR(stepped(fixed), exact, kAgreement * std::abs(exact));
}

TEST_P(CorrectionTest, Inconsistent)
{
    EXPECT_EQ(refined(inertial).outcome, Refinement::Outcome::Stalled);
    EXPECT_EQ(refined(fixed).outcome, Refinement::Outcome::Stalled);
}

TEST_P(CorrectionTest, Raised)
{
    fixed.prepare({}, true);
    fixed.first(kMu, 0.0);
    const Delta shifted = fixed.retry(report, expected, kMu).value();
    EXPECT_EQ(shifted.w, Fixed::kDelta);
    ASSERT_EQ(shifted.c, Fixed::kDelta);
    Real last = shifted.w;
    std::optional<Delta> trial = fixed.retry(report, expected, kMu);
    ASSERT_TRUE(trial.has_value());
    while (trial)
    {
        EXPECT_DOUBLE_EQ(trial->w, Fixed::kGrowth * last);
        EXPECT_EQ(trial->c, Fixed::kDelta);
        EXPECT_LE(trial->w, Fixed::kCeiling);
        last = trial->w;
        trial = fixed.retry(report, expected, kMu);
    }
    EXPECT_GT(Fixed::kGrowth * last, Fixed::kCeiling);
    fixed.first(kMu, 0.0);
    EXPECT_EQ(fixed.retry(report, expected, kMu).value().w, Fixed::kDelta);
    EXPECT_DOUBLE_EQ(fixed.retry(report, expected, kMu).value().w, Fixed::kGrowth * Fixed::kDelta);
}

TEST_P(CorrectionTest, Once)
{
    fixed.prepare({}, false);
    fixed.first(kMu, 0.0);
    EXPECT_EQ(fixed.retry(report, expected, kMu).value().c, Fixed::kDelta);
    EXPECT_FALSE(fixed.retry(report, expected, kMu).has_value());
}

TEST_P(CorrectionTest, Blind)
{
    fixed.prepare({}, false);
    report.claim = Report::Claim::Exact;
    EXPECT_TRUE(fixed.accepts(report, kExpected));
    report.claim = Report::Claim::None;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
    report.claim = Report::Claim::Perturbed;
    report.inertia.zero = 1;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
}

TEST_P(CorrectionTest, Judged)
{
    fixed.prepare(env->registry().make<LinearSolver>(GetParam(), lookup)->capabilities(), false);
    report.claim = Report::Claim::Exact;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
    report.inertia = kExpected;
    EXPECT_TRUE(fixed.accepts(report, kExpected));
}

TEST_P(CorrectionTest, Indefinite)
{
    const Deltas trials = corrected(inertial, curved(-6.0));
    EXPECT_EQ(report.inertia, expected);
    ASSERT_GE(trials.size(), 3U);
    EXPECT_EQ(trials[0].w, 0.0);
    EXPECT_EQ(trials[1].w, Inertial::kStart);
    for (std::size_t k = 2; k < trials.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(trials[k].w, Inertial::kFirstGrowth * trials[k - 1].w) << k;
    }
    for (const Delta &trial : trials)
    {
        EXPECT_EQ(trial.c, 0.0);
    }
}

TEST_P(CorrectionTest, Unmodified)
{
    EXPECT_EQ(corrected(inertial, curved(2.0)).size(), 1U);
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Singular)
{
    const Deltas trials = corrected(inertial, deficient(2.0));
    EXPECT_EQ(report.inertia, expected);
    ASSERT_EQ(trials.size(), 3U);
    EXPECT_EQ(trials[1].w, Inertial::kStart);
    EXPECT_EQ(trials[1].c, 0.0);
    EXPECT_EQ(trials[2].w, Inertial::kStart);
    EXPECT_DOUBLE_EQ(trials[2].c, Inertial::shift(kMu));
}

TEST_P(CorrectionTest, Cleared)
{
    const Deltas trials = corrected(inertial, detached(2.0));
    EXPECT_EQ(report.inertia, expected);
    ASSERT_EQ(trials.size(), 2U);
    EXPECT_EQ(trials[1].w, Inertial::kStart);
    EXPECT_EQ(trials[1].c, 0.0);
    const Delta grown = *inertial.stronger(kMu);
    EXPECT_DOUBLE_EQ(grown.w, Inertial::kFirstGrowth * Inertial::kStart);
    EXPECT_EQ(grown.c, 0.0);
}

TEST_P(CorrectionTest, Uncleared)
{
    inertial.first(kMu, 0.0);
    report.inertia.zero = 1;
    const Delta cleared = *inertial.retry(report, expected, kMu);
    EXPECT_EQ(cleared.w, Inertial::kStart);
    EXPECT_EQ(cleared.c, 0.0);
    report.inertia.zero = 0;
    const Delta shifted = *inertial.retry(report, expected, kMu);
    EXPECT_EQ(shifted.w, cleared.w);
    EXPECT_DOUBLE_EQ(shifted.c, Inertial::shift(kMu));
}

TEST_P(CorrectionTest, Fresh)
{
    const Real last = corrected(inertial, detached(2.0)).back().w;
    inertial.first(kMu, 0.0);
    inertial.retry(report, expected, kMu);
    const Delta plain = *inertial.retry(report, expected, kMu);
    EXPECT_DOUBLE_EQ(plain.w, Inertial::kGrowth * Inertial::kShrink * last);
    EXPECT_EQ(plain.c, 0.0);
    inertial.first(kMu, 0.0);
    report.inertia.zero = 1;
    EXPECT_EQ(inertial.retry(report, expected, kMu)->c, 0.0);
}

TEST_P(CorrectionTest, Dependent)
{
    inertial.prepare({}, true);
    inertial.first(kMu, 0.0);
    report.inertia.zero = 1;
    const Delta shifted = *inertial.retry(report, expected, kMu);
    EXPECT_EQ(shifted.w, Inertial::kStart);
    EXPECT_DOUBLE_EQ(shifted.c, Inertial::shift(kMu));
}

TEST_P(CorrectionTest, Shifted)
{
    const Deltas trials = corrected(inertial, deficient(-6.0));
    EXPECT_EQ(report.inertia, expected);
    ASSERT_GE(trials.size(), 4U);
    EXPECT_EQ(trials[1].c, 0.0);
    EXPECT_EQ(trials[2].w, trials[1].w);
    for (std::size_t k = 2; k < trials.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(trials[k].c, Inertial::shift(kMu)) << k;
    }
}

TEST_P(CorrectionTest, Late)
{
    const Real shift = Inertial::shift(kMu);
    inertial.first(kMu, 0.0);
    inertial.retry(report, expected, kMu);
    const Delta plain = *inertial.retry(report, expected, kMu);
    EXPECT_DOUBLE_EQ(plain.w, Inertial::kFirstGrowth * Inertial::kStart);
    EXPECT_EQ(plain.c, 0.0);
    report.inertia.zero = 1;
    const Delta shifted = *inertial.retry(report, expected, kMu);
    EXPECT_EQ(shifted.w, plain.w);
    EXPECT_DOUBLE_EQ(shifted.c, shift);
    const Delta again = *inertial.retry(report, expected, kMu);
    EXPECT_DOUBLE_EQ(again.w, Inertial::kFirstGrowth * shifted.w);
    EXPECT_DOUBLE_EQ(again.c, shift);
    report.inertia.zero = 0;
    const Delta grown = *inertial.retry(report, expected, kMu);
    EXPECT_DOUBLE_EQ(grown.w, Inertial::kFirstGrowth * again.w);
    EXPECT_DOUBLE_EQ(grown.c, shift);
    inertial.first(kMu, 0.0);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->c, 0.0);
}

TEST_P(CorrectionTest, Remembered)
{
    constexpr Real kRows = 1e-3;
    EXPECT_EQ(inertial.first(kMu, kRows).c, 0.0);
    report.inertia.zero = 1;
    inertial.retry(report, expected, kMu);
    EXPECT_EQ(inertial.first(kMu, kRows).c, 0.0);
    inertial.retry(report, expected, kMu);
    inertial.retry(report, expected, kMu);
    const Delta held = inertial.first(kMu, kRows);
    EXPECT_EQ(held.w, 0.0);
    EXPECT_EQ(held.c, kRows);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->c, kRows);
    EXPECT_EQ(inertial.stronger(kMu)->c, kRows);
    EXPECT_EQ(inertial.first(kMu, 0.0).c, 0.0);
    EXPECT_EQ(inertial.first(kMu, kRows).c, kRows);
}

TEST_P(CorrectionTest, Least)
{
    inertial.first(kMu, 0.0);
    report.inertia.zero = 1;
    inertial.retry(report, expected, kMu);
    inertial.retry(report, expected, kMu);
    const Real low = 0.5 * Inertial::shift(kMu);
    EXPECT_EQ(inertial.first(kMu, low).c, low);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->c, low);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->c, Inertial::shift(kMu));
}

TEST_P(CorrectionTest, Stronger)
{
    corrected(inertial, curved(2.0));
    const Delta start = *inertial.stronger(kMu);
    EXPECT_EQ(start.w, Inertial::kStart);
    EXPECT_EQ(start.c, 0.0);
    const Real last = corrected(inertial, curved(-6.0)).back().w;
    const Delta grown = *inertial.stronger(kMu);
    EXPECT_DOUBLE_EQ(grown.w, Inertial::kGrowth * last);
    EXPECT_EQ(grown.c, 0.0);
    inertial.first(kMu, 0.0);
    EXPECT_DOUBLE_EQ(inertial.stronger(kMu)->w, Inertial::kShrink * grown.w);
}

TEST_P(CorrectionTest, Strengthened)
{
    const Delta last = corrected(inertial, deficient(2.0)).back();
    const Delta grown = *inertial.stronger(kMu);
    EXPECT_DOUBLE_EQ(grown.w, Inertial::kFirstGrowth * last.w);
    EXPECT_DOUBLE_EQ(grown.c, Inertial::shift(kMu));
}

TEST_P(CorrectionTest, Grown)
{
    fixed.prepare({}, false);
    fixed.first(kMu, 0.0);
    EXPECT_FALSE(fixed.stronger(kMu).has_value());
    fixed.prepare({}, true);
    fixed.first(kMu, 0.0);
    const Delta grown = *fixed.stronger(kMu);
    EXPECT_DOUBLE_EQ(grown.w, Fixed::kGrowth * Fixed::kDelta);
    EXPECT_EQ(grown.c, 0.0);
}

TEST_P(CorrectionTest, Recalled)
{
    constexpr Real kRows = 1e-3;
    inertial.first(kMu, kRows);
    const Real last = inertial.retry(report, expected, kMu)->w;
    inertial.remember();
    inertial.first(kMu, 0.0);
    report.inertia.zero = 1;
    inertial.retry(report, expected, kMu);
    ASSERT_GT(inertial.retry(report, expected, kMu)->c, 0.0);
    inertial.recall();
    report.inertia.zero = 0;
    EXPECT_EQ(inertial.first(kMu, kRows).c, 0.0);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->w, Inertial::kShrink * last);
}

TEST_P(CorrectionTest, Memory)
{
    const Real last = corrected(inertial, curved(-6.0)).back().w;
    const Deltas trials = corrected(inertial, curved(-6.0));
    ASSERT_GE(trials.size(), 2U);
    EXPECT_DOUBLE_EQ(trials[1].w, Inertial::kShrink * last);
    for (std::size_t k = 2; k < trials.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(trials[k].w, Inertial::kGrowth * trials[k - 1].w) << k;
    }
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Regrown)
{
    const Real last = corrected(inertial, curved(-6.0)).back().w;
    const Deltas trials = corrected(inertial, curved(-600.0));
    ASSERT_GE(trials.size(), 3U);
    EXPECT_DOUBLE_EQ(trials[1].w, Inertial::kShrink * last);
    for (std::size_t k = 2; k < trials.size(); ++k)
    {
        EXPECT_DOUBLE_EQ(trials[k].w, Inertial::kGrowth * trials[k - 1].w) << k;
    }
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Kept)
{
    const Real last = corrected(inertial, curved(-6.0)).back().w;
    EXPECT_EQ(corrected(inertial, curved(2.0)).size(), 1U);
    EXPECT_DOUBLE_EQ(corrected(inertial, curved(-6.0))[1].w, Inertial::kShrink * last);
}

TEST_P(CorrectionTest, Floor)
{
    corrected(inertial, curved(-6.0));
    for (int k = 0; k < kSearches; ++k)
    {
        inertial.first(kMu, 0.0);
        inertial.retry(report, expected, kMu);
    }
    inertial.first(kMu, 0.0);
    const std::optional<Delta> trial = inertial.retry(report, expected, kMu);
    ASSERT_TRUE(trial.has_value());
    EXPECT_EQ(trial->w, Inertial::kFloor);
}

TEST_P(CorrectionTest, Ceiling)
{
    inertial.first(kMu, 0.0);
    std::optional<Delta> trial = inertial.retry(report, expected, kMu);
    Real last = 0.0;
    while (trial)
    {
        EXPECT_LE(trial->w, Inertial::kCeiling);
        last = trial->w;
        trial = inertial.retry(report, expected, kMu);
    }
    EXPECT_GT(Inertial::kFirstGrowth * last, Inertial::kCeiling);
    inertial.first(kMu, 0.0);
    EXPECT_EQ(inertial.retry(report, expected, kMu)->w, Inertial::kStart);
}

TEST_P(CorrectionTest, Constants)
{
    EXPECT_EQ(Inertial::kFloor, 1e-20);
    EXPECT_EQ(Inertial::kStart, 1e-4);
    EXPECT_EQ(Inertial::kCeiling, 1e40);
    EXPECT_EQ(Inertial::kShift, 1e-8);
    EXPECT_EQ(Inertial::kFirstGrowth, 100.0);
    EXPECT_EQ(Inertial::kGrowth, 8.0);
    EXPECT_EQ(Inertial::kShrink, 1.0 / 3.0);
    EXPECT_EQ(Inertial::kShiftPower, 0.25);
    EXPECT_DOUBLE_EQ(Inertial::shift(1e-4), 1e-9);
}

TEST_P(CorrectionTest, Overshoot)
{
    constexpr Real kOvershoot = 10.0;
    fixed.prepare({}, true);
    for (const Real least : {3e-8, 2e-6, 5e-3, 7.0})
    {
        const Real decades = std::ceil(std::log10(least / Fixed::kDelta));
        fixed.first(kMu, 0.0);
        Real w = fixed.retry(report, expected, kMu).value().w;
        int retries = 0;
        for (; retries < kSearches && w < least; ++retries)
        {
            w = fixed.retry(report, expected, kMu).value().w;
        }
        EXPECT_GE(w, least) << least;
        EXPECT_LT(w, kOvershoot * least) << least;
        EXPECT_LE(retries, decades) << least;
    }
}

TEST_P(CorrectionTest, Unsupported)
{
    EXPECT_EQ(failure([this] { inertial.prepare({}, false); }),
              "unsupported: option 'ipm_correct': inertia needs a linear solver that counts its "
              "pivots exactly");
    EXPECT_NO_THROW(
        inertial.prepare(env->registry().make<LinearSolver>(GetParam(), lookup)->capabilities(),
                         false));
}

TEST_P(CorrectionTest, Definite)
{
    EXPECT_NO_THROW(inertial.prepare({}, true));
    report.claim = Report::Claim::Exact;
    EXPECT_TRUE(inertial.accepts(report, kExpected));
    report.inertia.zero = 1;
    EXPECT_FALSE(inertial.accepts(report, kExpected));
}

INSTANTIATE_TEST_SUITE_P(Solvers,
                         CorrectionTest,
                         testing::ValuesIn(registered<LinearSolver, linalg_env>()),
                         brick_name);
