#include "contract.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/augmented.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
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
using biyos::ipm::Augmented;
using biyos::ipm::Blocks;
using biyos::ipm::Fixed;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Values;
using biyos::linalg::Inertia;
using biyos::linalg::LinearSolver;
using biyos::linalg::Refining;
using biyos::linalg::Report;
using biyos::test::Bound;
using biyos::test::brick_name;
using biyos::test::linalg_env;
using biyos::test::Quadratic;
using biyos::test::registered;
using biyos::test::Row;

using Reals = std::vector<Real>;

constexpr Real kMu = 0.1;
const Inertia kExpected{.positive = 2, .negative = 1, .zero = 0};

Quadratic curved(Real curvature)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0, 0.0}, .quadratic = {curvature, 0.0, 0.0, curvature}}, variables, rows};
}

Quadratic deficient()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 2.0},
                                       {.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const Row row{.function = {.linear = {1.0, 1.0, 0.0}, .quadratic = {}},
                  .bound = {.lower = 1.0, .upper = 1.0}};
    const std::vector<Row> rows{row, row};
    const Reals quadratic{2.0, 0.0, 0.0, 0.0, 2.0, 0.0, 0.0, 0.0, 0.0};
    return {{.linear = {1.0, 0.0, 0.0}, .quadratic = quadratic}, variables, rows};
}

class CorrectionTest : public testing::TestWithParam<std::string>
{
  protected:
    Inertia factored(Quadratic problem)
    {
        TimingTree tree;
        const Timing timing{env->stream(), tree};
        Form form = Form::build(problem, lookup, timing);
        const Blocks blocks(form);
        Values values = form.values();
        Iterate iterate(form.counts(), blocks.size());
        iterate.x.assign(iterate.x.size(), 0.5);
        iterate.w.assign(iterate.w.size(), 1.0);
        form.evaluate(iterate.x, values, timing);
        Reals hessian(to_size(form.hessian_pattern().entries()));
        form.hessian(iterate.x, 1.0, Reals(iterate.lambda.size()), hessian, timing);
        const std::unique_ptr<LinearSolver> solver =
            env->registry().make<LinearSolver>(GetParam(), lookup);
        Augmented kkt(env->registry().make<Refining>("classic", lookup),
                      biyos::linalg::settings_of(lookup));
        kkt.prepare(form, blocks, *solver, timing);
        expected = kkt.expected();
        report = kkt.assemble(iterate, values, hessian, fixed.first(kMu), timing);
        return report.inertia;
    }

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    Fixed fixed;
    Inertia expected{};
    Report report{};
};

}

TEST_P(CorrectionTest, First)
{
    EXPECT_EQ(fixed.first(kMu).w, Fixed::kDelta);
    EXPECT_EQ(fixed.first(kMu).c, Fixed::kDelta);
}

TEST_P(CorrectionTest, Convex)
{
    EXPECT_EQ(factored(curved(2.0)), (Inertia{.positive = 2, .negative = 1, .zero = 0}));
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Deficient)
{
    EXPECT_EQ(factored(deficient()), (Inertia{.positive = 3, .negative = 2, .zero = 0}));
    EXPECT_EQ(report.inertia, expected);
}

TEST_P(CorrectionTest, Nonconvex)
{
    EXPECT_EQ(factored(curved(-6.0)), (Inertia{.positive = 1, .negative = 2, .zero = 0}));
    EXPECT_NE(report.inertia, expected);
    EXPECT_FALSE(fixed.retry(report, expected, kMu).has_value());
}

TEST_P(CorrectionTest, Blind)
{
    fixed.prepare({});
    report.claim = Report::Claim::Exact;
    EXPECT_TRUE(fixed.accepts(report, kExpected));
    report.claim = Report::Claim::None;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
    report.claim = Report::Claim::Perturbed;
    report.zeros = {0};
    report.inertia.zero = 1;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
}

TEST_P(CorrectionTest, Judged)
{
    fixed.prepare(env->registry().make<LinearSolver>(GetParam(), lookup)->capabilities());
    report.claim = Report::Claim::Exact;
    EXPECT_FALSE(fixed.accepts(report, kExpected));
    report.inertia = kExpected;
    EXPECT_TRUE(fixed.accepts(report, kExpected));
}

INSTANTIATE_TEST_SUITE_P(Solvers,
                         CorrectionTest,
                         testing::ValuesIn(registered<LinearSolver, linalg_env>()),
                         brick_name);
