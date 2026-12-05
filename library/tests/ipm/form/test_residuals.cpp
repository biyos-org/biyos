#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/complementarity.hpp"
#include "core/stopping/feasibility.hpp"
#include "core/stopping/stationarity.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "held.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::measure;
using biyos::ipm::Problem;
using biyos::ipm::Recorder;
using biyos::ipm::Relaxed;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::stopping::Complementarity;
using biyos::stopping::Entry;
using biyos::stopping::Feasibility;
using biyos::stopping::Multipliers;
using biyos::stopping::Record;
using biyos::stopping::scaled_by;
using biyos::stopping::Stationarity;
using biyos::stopping::Verdict;
using biyos::test::Bound;
using biyos::test::Function;
using biyos::test::held;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Shaped;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kRounding = 1e-14;

Function identity(std::vector<Real> linear)
{
    return {.linear = std::move(linear),
            .quadratic =
                {1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0}};
}

Quadratic kkt(std::vector<Real> linear)
{
    const Band loose{.absolute = 2e-4, .relative = 3e-4};
    const Band tight{.absolute = 1e-4, .relative = 1e-3};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = 0.2},
                                       {.lower = -kInfinity, .upper = kInfinity, .own = loose},
                                       {.lower = 1.0, .upper = 1.0},
                                       {.lower = 0.5, .upper = 10.0}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 1.0, 1.0, 0.0}, .quadratic = {}},
         .bound = {.lower = 2.0, .upper = 2.0}},
        {.function = {.linear = {0.0, 1.0, 0.0, -1.0}, .quadratic = {}},
         .bound = {.lower = 0.3, .upper = 5.0}},
        {.function = {.linear = {1.0, 0.0, 0.0, 1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = 3.0}},
        {.function =
             {.linear = {0.0, 0.0, 0.0, 0.0},
              .quadratic =
                  {0.0, 0.0, 0.0, 0.0, 0.0, 2.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0}},
         .bound = {.lower = -kInfinity, .upper = 1.0, .own = tight}}};
    return {identity(std::move(linear)), variables, rows};
}

Quadratic known()
{
    return kkt({0.8, 1.4, 0.0, 0.8});
}

Iterate solution(const Form &form)
{
    Iterate iterate(form.counts());
    iterate.x = {0.2, 0.8, 0.5};
    iterate.s = {0.3, 0.7, 0.64};
    iterate.lambda = {1.5, 0.7, 0.0, 0.0};
    iterate.zl = {5.0, 5.0, 2.0};
    iterate.zu = {0.5, 7.0, 0.0};
    iterate.vl = {0.7, 3.0, 4.0};
    iterate.vu = {0.0, 0.0, 0.0};
    return iterate;
}

Iterate relaxed_solution(const Form &form)
{
    const Relaxed &relaxed = form.relaxed();
    const Real x0 = relaxed.x.upper[0];
    const Real x1 = 1.0 - x0;
    const Real x3 = relaxed.x.lower[2];
    Iterate iterate(form.counts());
    iterate.x = {x0, x1, x3};
    iterate.s = {x1 - x3, x0 + x3, x1 * x1};
    iterate.lambda = {x1 + 1.4, 0.0, 0.0, 0.0};
    iterate.zl = {0.0, 0.0, x3 + 0.8};
    iterate.zu = {x1 + 1.4 - x0 - 0.8, 0.0, 0.0};
    return iterate;
}

void expect_zero(std::span<const Real> values)
{
    for (const Real value : values)
    {
        EXPECT_NEAR(value, 0.0, kRounding);
    }
}

class ResidualTest : public testing::Test
{
  protected:
    struct Run
    {
        Values values;
        Residuals residuals;
        Record record;
    };

    Run run(Form &form, const Iterate &iterate, Real mu)
    {
        Run result{.values = form.values(), .residuals = Residuals(form.counts()), .record = {}};
        form.evaluate(iterate.x, result.values, timing);
        measure(form, result.values, iterate, mu, result.residuals, timing);
        recorder.emplace(form);
        result.record = recorder->record(result.values, iterate, result.residuals, timing);
        return result;
    }

    Form form(Problem &problem) { return Form::build(problem, Lookup(options), timing); }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    std::optional<Recorder> recorder;
};

}

TEST_F(ResidualTest, Kkt)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Run result = run(built, relaxed_solution(built), 0.0);
    const Residuals &residuals = result.residuals;
    EXPECT_GT(built.relaxed().x.upper[0], 0.2);
    expect_zero(residuals.dual.x);
    expect_zero(residuals.dual.s);
    expect_zero(residuals.primal);
    expect_zero(residuals.lower.x);
    expect_zero(residuals.lower.s);
    expect_zero(residuals.upper.x);
    expect_zero(residuals.upper.s);
    EXPECT_NEAR(*result.record.stationarity, 0.0, kRounding);
    EXPECT_EQ(*result.record.complementarity, 0.0);
}

TEST_F(ResidualTest, Unrelaxed)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Run result = run(built, solution(built), 0.0);
    expect_zero(result.residuals.dual.x);
    expect_zero(result.residuals.dual.s);
    expect_zero(result.residuals.primal);
    EXPECT_NEAR(*result.record.stationarity, 0.0, kRounding);
    EXPECT_NEAR(*result.record.complementarity, 2.0 * 1e-8, 1e-15);
}

TEST_F(ResidualTest, Optimum)
{
    for (const Real bound : {100.0, 1e4})
    {
        const std::vector<Bound> variables{{.lower = -kInfinity, .upper = bound}};
        Quadratic problem({.linear = {-2.0 * bound}, .quadratic = {1.0}}, variables, {});
        Form built = form(problem);
        Iterate iterate(built.counts());
        iterate.x[0] = built.relaxed().x.upper[0];
        iterate.zu[0] = 2.0 * bound - iterate.x[0];
        const Run result = run(built, iterate, 0.0);
        const Lookup lookup(options);
        EXPECT_GT(iterate.x[0], bound);
        EXPECT_EQ(Feasibility(lookup).check(result.record).verdict, Verdict::Held);
        EXPECT_EQ(Stationarity(lookup).check(result.record).verdict, Verdict::Held);
        EXPECT_EQ(Complementarity(lookup).check(result.record).verdict, Verdict::Held);
    }
}

TEST_F(ResidualTest, Gaps)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Run result = run(built, solution(built), 0.25);
    const Residuals &residuals = result.residuals;
    EXPECT_EQ(residuals.lower.x[0], 0.0);
    EXPECT_EQ(residuals.lower.x[1], 0.0);
    EXPECT_NEAR(residuals.lower.x[2], 2.0 * 1e-8 - 0.25, kRounding);
    EXPECT_NEAR(residuals.upper.x[0], 0.5 * 1e-8 - 0.25, kRounding);
    EXPECT_EQ(residuals.upper.x[1], 0.0);
    EXPECT_NEAR(residuals.upper.x[2], -0.25, kRounding);
    EXPECT_NEAR(residuals.lower.s[0], 0.7 * 1e-8 - 0.25, kRounding);
    EXPECT_EQ(residuals.lower.s[1], 0.0);
    EXPECT_EQ(residuals.lower.s[2], 0.0);
    EXPECT_NEAR(residuals.upper.s[0], -0.25, kRounding);
    EXPECT_NEAR(residuals.upper.s[1], -0.25, kRounding);
    EXPECT_NEAR(residuals.upper.s[2], -0.25, kRounding);
}

TEST_F(ResidualTest, Sign)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.zl[2] = 3.0;
    iterate.zu[0] = 3.5;
    iterate.vu[0] = 4.0;
    iterate.vu[1] = 6.0;
    const Run result = run(built, iterate, 0.0);
    EXPECT_NEAR(result.residuals.dual.x[0], 3.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.x[2], -1.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.s[0], 4.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.s[1], 6.0, kRounding);
    EXPECT_NEAR(result.residuals.upper.s[0], (4.7 + 5e-8) * 4.0, kRounding);
    EXPECT_NEAR(result.residuals.upper.s[1], (2.3 + 3e-8) * 6.0, kRounding);
    EXPECT_NEAR(*result.record.stationarity, 6.0, kRounding);
}

TEST_F(ResidualTest, Primal)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.x[0] = 0.5;
    iterate.s[1] = 0.25;
    const Run result = run(built, iterate, 0.0);
    EXPECT_NEAR(result.residuals.primal[0], 0.3, kRounding);
    EXPECT_NEAR(result.residuals.primal[1], 0.0, kRounding);
    EXPECT_NEAR(result.residuals.primal[2], 0.75, kRounding);
    EXPECT_NEAR(result.residuals.primal[3], 0.0, kRounding);
}

TEST_F(ResidualTest, Scales)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.lambda[0] = -1.5;
    iterate.zu[0] = -0.5;
    const Run result = run(built, iterate, 0.0);
    EXPECT_DOUBLE_EQ(*result.record.scales.gradient, 2.2);
    const Multipliers &multipliers = *result.record.scales.multipliers;
    EXPECT_EQ(held(multipliers.rows), (std::vector<Real>{-1.5, 0.7, 0.0, 0.0}));
    EXPECT_EQ(held(multipliers.bounds), (std::vector<Real>{2.0, -0.5, 0.0, 0.7, 0.0, 0.0, 0.0}));
}

TEST_F(ResidualTest, Empty)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    Quadratic problem({.linear = {-3.0}, .quadratic = {}}, variables, {});
    Form built = form(problem);
    const Run result = run(built, Iterate(built.counts()), 0.0);
    EXPECT_EQ(*result.record.scales.gradient, 3.0);
    EXPECT_TRUE(result.record.scales.multipliers->rows.empty());
    EXPECT_TRUE(result.record.scales.multipliers->bounds.empty());
    EXPECT_EQ(*result.record.stationarity, 3.0);
}

TEST_F(ResidualTest, Original)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.x[0] = built.relaxed().x.upper[0];
    iterate.s[0] = built.relaxed().s.lower[0];
    const Run result = run(built, iterate, 0.0);
    EXPECT_EQ(result.residuals.upper.x[0], 0.0);
    EXPECT_EQ(result.residuals.lower.s[0], 0.0);
    const std::span<const Entry> bounds = *result.record.bounds;
    ASSERT_EQ(bounds.size(), 4U);
    EXPECT_EQ(bounds[0].upper, 0.2);
    EXPECT_GT(bounds[0].value, bounds[0].upper);
    EXPECT_EQ(bounds[2].value, 1.0);
    EXPECT_EQ(bounds[2].lower, 1.0);
    EXPECT_EQ(bounds[3].value, 0.5);
    EXPECT_EQ(bounds[3].upper, 10.0);
    const std::span<const Entry> rows = *result.record.rows;
    ASSERT_EQ(rows.size(), 4U);
    EXPECT_EQ(rows[1].lower, 0.3);
    EXPECT_EQ(rows[1].upper, 5.0);
    EXPECT_NEAR(rows[1].value, 0.3, kRounding);
    EXPECT_NEAR(rows[2].value, built.relaxed().x.upper[0] + 0.5, kRounding);
    EXPECT_EQ(rows[2].lower, -kInfinity);
    EXPECT_NEAR(rows[3].value, 0.64, kRounding);
    EXPECT_NEAR(*result.record.complementarity, 2.0 * 1e-8, 1e-15);
    const Tolerances tolerances{Lookup(options)};
    EXPECT_TRUE(tolerances.satisfies_upper(bounds[0].value, bounds[0].upper, bounds[0].own));
}

TEST_F(ResidualTest, Own)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Run result = run(built, solution(built), 0.0);
    const std::span<const Entry> bounds = *result.record.bounds;
    const std::span<const Entry> rows = *result.record.rows;
    EXPECT_TRUE(std::isnan(bounds[0].own.absolute));
    EXPECT_EQ(bounds[1].own.absolute, 2e-4);
    EXPECT_EQ(bounds[1].own.relative, 3e-4);
    EXPECT_TRUE(std::isnan(rows[0].own.relative));
    EXPECT_EQ(rows[3].own.absolute, 1e-4);
    EXPECT_EQ(rows[3].own.relative, 1e-3);
}

TEST_F(ResidualTest, Nan)
{
    Quadratic problem = kkt({kNan, 1.4, 0.0, 0.8});
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.zu[0] = kNan;
    const Run result = run(built, iterate, 0.0);
    EXPECT_TRUE(std::isnan(result.residuals.dual.x[0]));
    EXPECT_TRUE(std::isnan(result.residuals.upper.x[0]));
    EXPECT_TRUE(std::isnan(*result.record.stationarity));
    EXPECT_TRUE(std::isnan(*result.record.complementarity));
    EXPECT_TRUE(std::isnan(*result.record.scales.gradient));
    const Band band{.absolute = 1e-3, .relative = 1e-6};
    EXPECT_TRUE(std::isnan(scaled_by(0.0, 1.0, *result.record.scales.multipliers, band).scale));
}

TEST_F(ResidualTest, Unbounded)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    const Run reference = run(built, iterate, 0.0);
    iterate.zl[0] = kNan;
    iterate.zu[1] = kInfinity;
    iterate.vl[1] = kNan;
    const Run result = run(built, iterate, 0.0);
    EXPECT_EQ(result.residuals.dual.x, reference.residuals.dual.x);
    EXPECT_EQ(result.residuals.dual.s, reference.residuals.dual.s);
    EXPECT_EQ(result.residuals.lower.x, reference.residuals.lower.x);
    EXPECT_EQ(result.residuals.upper.x, reference.residuals.upper.x);
    EXPECT_EQ(result.residuals.lower.s, reference.residuals.lower.s);
}

TEST_F(ResidualTest, Fixed)
{
    Shaped shaped;
    shaped.upper = shaped.lower;
    shaped.row_upper = shaped.row_lower;
    Form built = form(shaped);
    ASSERT_EQ(built.counts().variables, 0);
    ASSERT_EQ(built.counts().slacks, 0);
    for (const Real lambda : {kNan, kInfinity, -kInfinity})
    {
        Iterate iterate(built.counts());
        iterate.lambda[0] = lambda;
        const Run result = run(built, iterate, 0.0);
        EXPECT_EQ(*result.record.stationarity, 0.0);
        EXPECT_EQ(Stationarity(Lookup(options)).check(result.record).verdict, Verdict::Failed);
        EXPECT_EQ(Complementarity(Lookup(options)).check(result.record).verdict, Verdict::Held);
    }
}

TEST_F(ResidualTest, Row)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.x[0] = kNan;
    const Run result = run(built, iterate, 0.0);
    EXPECT_TRUE(std::isnan(result.residuals.primal[0]));
    EXPECT_TRUE(std::isnan(result.residuals.primal[2]));
    EXPECT_TRUE(std::isnan((*result.record.bounds)[0].value));
    EXPECT_TRUE(std::isnan((*result.record.rows)[0].value));
}

TEST_F(ResidualTest, Sizes)
{
    Quadratic problem = known();
    const Form built = form(problem);
    const Residuals residuals(built.counts());
    EXPECT_EQ(residuals.dual.x.size(), 3U);
    EXPECT_EQ(residuals.dual.s.size(), 3U);
    EXPECT_EQ(residuals.primal.size(), 4U);
    EXPECT_EQ(residuals.lower.x.size(), 3U);
    EXPECT_EQ(residuals.lower.s.size(), 3U);
    EXPECT_EQ(residuals.upper.x.size(), 3U);
    EXPECT_EQ(residuals.upper.s.size(), 3U);
}
