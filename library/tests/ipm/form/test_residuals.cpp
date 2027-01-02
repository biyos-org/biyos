#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/convergence/complementarity.hpp"
#include "core/stopping/convergence/feasibility.hpp"
#include "core/stopping/convergence/stationarity.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "held.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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
using biyos::Noisy;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Bounds;
using biyos::ipm::Evidence;
using biyos::ipm::Extent;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::measure;
using biyos::ipm::measure_noise;
using biyos::ipm::measure_rounding;
using biyos::ipm::primal;
using biyos::ipm::Problem;
using biyos::ipm::Proof;
using biyos::ipm::Recorder;
using biyos::ipm::Relaxed;
using biyos::ipm::Residuals;
using biyos::ipm::stationarity_of;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::stopping::Complementarity;
using biyos::stopping::Entry;
using biyos::stopping::Feasibility;
using biyos::stopping::Gaps;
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
constexpr Real kEpsilon = std::numeric_limits<Real>::epsilon();
constexpr Real kLarge = 1e8;
constexpr Real kWeight = 1e5;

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

Quadratic separated(Real coefficient = 1.0)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0}};
    const std::vector<Row> rows{{.function = {.linear = {coefficient}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = kInfinity}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

Quadratic ranged()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 2.0, .upper = 3.0}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

Quadratic unbounded(Real coefficient)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {coefficient}, .quadratic = {}},
                                 .bound = {.lower = 2.0, .upper = 2.0}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

class Edged final : public Quadratic
{
  public:
    using Quadratic::Quadratic;

    std::vector<Extent> extents(const Bounds &) const override { return edges; }

    std::vector<Extent> edges;
};

template <class Kind = Quadratic>
Kind crossed(Bound box = {.lower = -kInfinity, .upper = kInfinity})
{
    const std::vector<Bound> variables{box};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 2.0, .upper = 2.0}},
        {.function = {.linear = {1.0}, .quadratic = {}},
         .bound = {.lower = 5.0, .upper = kInfinity}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

Quadratic banded(Real lower, Band own)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0, .own = own}};
    const std::vector<Row> rows{{.function = {.linear = {1.0}, .quadratic = {}},
                                 .bound = {.lower = lower, .upper = kInfinity, .own = own}}};
    return {{.linear = {1.0}, .quadratic = {}}, variables, rows};
}

Iterate blank(const Form &form)
{
    return Iterate(form.counts(), Blocks(form).size());
}

Iterate solution(const Form &form)
{
    Iterate iterate = blank(form);
    iterate.x = {0.2, 0.8, 0.5};
    iterate.s = {0.3, 0.7, 0.64};
    iterate.lambda = {1.5, 0.7, 0.0, 0.0};
    iterate.w = {2.0, 0.5, 0.0, 0.7, 0.0, 0.0, 0.0};
    return iterate;
}

Iterate relaxed_solution(const Form &form)
{
    const Relaxed &relaxed = form.relaxed();
    const Real x0 = relaxed.x.upper[0];
    const Real x1 = 1.0 - x0;
    const Real x3 = relaxed.x.lower[2];
    Iterate iterate = blank(form);
    iterate.x = {x0, x1, x3};
    iterate.s = {x1 - x3, x0 + x3, x1 * x1};
    iterate.lambda = {x1 + 1.4, 0.0, 0.0, 0.0};
    iterate.w = {x3 + 0.8, x1 + 1.4 - x0 - 0.8, 0.0, 0.0, 0.0, 0.0, 0.0};
    return iterate;
}

Quadratic boxed()
{
    const std::vector<Bound> variables{{.lower = -1.0, .upper = 4.0},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {2.0, -3.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 5.0}},
                                {.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = -0.5, .upper = -0.5}}};
    return {{.linear = {0.5, -7.0}, .quadratic = {}}, variables, rows};
}

Iterate boxed_iterate(const Form &form)
{
    Iterate iterate = blank(form);
    iterate.x = {3.0, 1.0};
    iterate.s = {-4.0};
    iterate.lambda = {-1.5, 4.0};
    iterate.w = {0.25, 6.0, 1.0, 0.125};
    return iterate;
}

std::vector<Real> nudged(std::size_t code)
{
    constexpr std::array<Real, 3> kTowards{0.0, 1.0, 2.0};
    std::vector<Real> x(3);
    for (Real &value : x)
    {
        value = std::nextafter(1.0, kTowards[code % 3]);
        code /= 3;
    }
    return x;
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
        recorder.reset();
        blocks.emplace(form);
        Run result{.values = form.values(),
                   .residuals = Residuals(form.counts(), blocks->size()),
                   .record = {}};
        form.evaluate(iterate.x, result.values, timing);
        measure(form, *blocks, result.values, iterate, mu, result.residuals, timing);
        recorder.emplace(form, *blocks, Tolerances(Lookup(options)));
        result.record = recorder->record(result.values, iterate, result.residuals, timing);
        return result;
    }

    Residuals noise_of(Form &form, const Iterate &iterate)
    {
        const Run result = run(form, iterate, 0.0);
        Residuals noise(form.counts(), blocks->size());
        measure_noise(form, *blocks, result.values, iterate, Tolerances(Lookup(options)), noise);
        return noise;
    }

    Residuals rounding_of(Form &form, const Iterate &iterate)
    {
        const Run result = run(form, iterate, 0.0);
        Residuals rounding(form.counts(), blocks->size());
        measure_rounding(form, *blocks, result.values, iterate, rounding);
        return rounding;
    }

    Form form(Problem &problem) { return Form::build(problem, Lookup(options), timing); }

    struct Point
    {
        std::vector<Real> x;
        std::vector<Real> rows;
        std::vector<Real> bounds;
    };

    Evidence evidence(Problem &problem, const Point &point)
    {
        Form built = form(problem);
        const Blocks pairs(built);
        Values values = built.values();
        built.evaluate(point.x, values, timing);
        Recorder judge(built, pairs, Tolerances(Lookup(options)));
        Iterate iterate(built.counts(), pairs.size());
        const std::vector<Real> none(iterate.w.size());
        iterate.x = point.x;
        iterate.lambda = point.rows;
        pairs.take(point.bounds, none, iterate.w);
        return judge.evidence(values, iterate, timing);
    }

    Evidence evidence(Problem &problem, Real x, const std::vector<Real> &rows)
    {
        return evidence(problem, {.x = {x}, .rows = rows, .bounds = {0.0}});
    }

    Real share(Problem &problem, const Point &point) { return evidence(problem, point).share(); }

    Real share(Problem &problem, const std::vector<Real> &x)
    {
        Form built = form(problem);
        const Blocks pairs(built);
        Values values = built.values();
        built.evaluate(x, values, timing);
        Recorder judge(built, pairs, Tolerances(Lookup(options)));
        return judge.share(values, x);
    }

    Real allowance(Real bound) const { return Tolerances(Lookup(options)).allowance(bound, {}); }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    std::optional<Blocks> blocks;
    std::optional<Recorder> recorder;
};

}

TEST_F(ResidualTest, Share)
{
    Quadratic bounds = separated();
    EXPECT_NEAR(share(bounds, {.x = {0.75}, .rows = {1.0}, .bounds = {-1.0}}) * 3e-6,
                1.0,
                kRounding);
    EXPECT_NEAR(share(bounds, {.x = {0.25}, .rows = {40.0}, .bounds = {-40.0}}) * 3e-6,
                1.0,
                kRounding);
    Quadratic rows = crossed();
    EXPECT_NEAR(share(rows, {.x = {3.0}, .rows = {-1.0, 1.0}, .bounds = {0.0}}) * 7e-6,
                3.0,
                kRounding);
    EXPECT_LT(share(rows, {.x = {3.0}, .rows = {1.0, 0.0}, .bounds = {0.0}}), 0.0);
}

TEST_F(ResidualTest, EdgeShare)
{
    constexpr Real kRoom = 2e-7;
    Shaped shaped;
    shaped.edges = {{.lower = -kRoom}};
    EXPECT_NEAR(share(shaped, {.x = {-1e-7}, .rows = {0.0}, .bounds = {1.0}}), 0.5, kRounding);
    EXPECT_NEAR(share(shaped, {.x = {1.0 + 1e-7}, .rows = {0.0}, .bounds = {-1.0}}) *
                    allowance(1.0),
                1e-7,
                kRounding);
}

TEST_F(ResidualTest, PointShare)
{
    const Band own{.absolute = 0.5, .relative = 0.0};
    Quadratic problem = banded(0.75, own);
    EXPECT_EQ(share(problem, {0.875}), 0.0);
    EXPECT_EQ(share(problem, {0.5}), 0.5);
    EXPECT_EQ(share(problem, {1.125}), 0.25);
    EXPECT_EQ(share(problem, {-0.25}), 2.0);
}

TEST_F(ResidualTest, Inexact)
{
    for (const Real half : {10.0, kLarge, kInfinity})
    {
        SCOPED_TRACE(half);
        Quadratic problem = crossed({.lower = -half, .upper = half});
        EXPECT_NEAR(share(problem, {.x = {3.0}, .rows = {-1.0, 1.0 + 1e-7}, .bounds = {0.0}}) *
                        7e-6,
                    3.0,
                    1e-6);
    }
}

TEST_F(ResidualTest, Fall)
{
    Quadratic problem = crossed();
    EXPECT_NEAR(evidence(problem, 3.0, {-1.0, 1.5}).fall, 1.5, kRounding);
    EXPECT_NEAR(evidence(problem, 0.5, {-1.0, 1.5}).fall, 0.5, kRounding);
    EXPECT_NEAR(evidence(problem, -3.0, {-1.5, 1.0}).fall, 1.5, kRounding);
    EXPECT_EQ(evidence(problem, 2.0, {-1.0, 1.0}).fall, 0.0);
}

TEST_F(ResidualTest, FallSides)
{
    Quadratic problem = crossed({.lower = 0.0, .upper = 1.0});
    const Real spare = allowance(1.0);
    for (const Real bound : {-1.0, 0.0, 1.0})
    {
        const Evidence up = evidence(problem, {.x = {0.75}, .rows = {1.0, 1.0}, .bounds = {bound}});
        const Evidence down =
            evidence(problem, {.x = {0.75}, .rows = {-1.0, 0.5}, .bounds = {bound}});
        EXPECT_NEAR(up.fall, 2.0 * (0.25 + spare), kRounding);
        EXPECT_NEAR(down.fall, 0.5 * (0.75 + spare), kRounding);
    }
    EXPECT_NEAR(evidence(problem, 1.0, {1.0, 0.0}).fall, spare, kRounding);
}

TEST_F(ResidualTest, FallScaled)
{
    Quadratic problem = crossed({.lower = -kLarge, .upper = kLarge});
    EXPECT_NEAR(evidence(problem, 3.0, {-1.0, 1.5}).fall, 1.5, kRounding);
    EXPECT_NEAR(evidence(problem, 3.0, {-1.5, 1.0}).fall, 1.5, kRounding);
}

TEST_F(ResidualTest, FallOpen)
{
    const Real spare = allowance(1.0);
    Quadratic above = crossed({.lower = -kInfinity, .upper = 1.0});
    EXPECT_NEAR(evidence(above, 0.75, {1.0, 1.0}).fall, 2.0 * (0.25 + spare), kRounding);
    EXPECT_NEAR(evidence(above, 0.75, {-1.0, 0.5}).fall, 0.5, kRounding);
    Quadratic below = crossed({.lower = 0.0, .upper = kInfinity});
    EXPECT_NEAR(evidence(below, 0.75, {1.0, 1.0}).fall, 2.0, kRounding);
    EXPECT_NEAR(evidence(below, 0.75, {-1.0, 0.5}).fall, 0.5 * (0.75 + spare), kRounding);
}

TEST_F(ResidualTest, FallEdge)
{
    constexpr Real kRoom = 2e-7;
    Edged problem = crossed<Edged>({.lower = 0.0, .upper = 1.0});
    problem.edges = {{.lower = -kRoom, .upper = 1.0 + kRoom}};
    EXPECT_NEAR(evidence(problem, 0.75, {1.0, 1.0}).fall, 2.0 * (0.25 + kRoom), kRounding);
    EXPECT_NEAR(evidence(problem, 0.75, {-1.0, 0.5}).fall, 0.5 * (0.75 + kRoom), kRounding);
}

TEST_F(ResidualTest, FallNarrow)
{
    constexpr Real kWidth = 0.5;
    Quadratic problem = crossed({.lower = -kLarge, .upper = -kLarge + kWidth});
    const Evidence narrow = evidence(problem, -kLarge, {0.0, 1.0});
    const Real reach = kWidth + allowance(kLarge - kWidth);
    EXPECT_NEAR(narrow.fall / reach, 1.0, kRounding);
    EXPECT_EQ(narrow.proof(), Proof::Local);
}

TEST_F(ResidualTest, FallExact)
{
    constexpr Real kLeft = 0x1p-55;
    std::vector<Row> rows;
    for (const Real coefficient : {0.1, 0.2, -0.3})
    {
        rows.push_back({.function = {.linear = {coefficient}, .quadratic = {}},
                        .bound = {.lower = 1.0, .upper = kInfinity}});
    }
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    Quadratic problem({.linear = {1.0}, .quadratic = {}}, variables, rows);
    EXPECT_EQ(evidence(problem, kLarge, {1.0, 1.0, 1.0}).fall, kLeft * kLarge);
    EXPECT_EQ(evidence(problem, kLarge, {3.0, 0.0, 1.0}).fall, kLeft * kLarge);
}

TEST_F(ResidualTest, FallSupported)
{
    const Row row{.function = {.linear = {1.0}, .quadratic = {}},
                  .bound = {.lower = 1.0, .upper = kInfinity}};
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    Quadratic problem({.linear = {1.0}, .quadratic = {}}, variables, std::vector<Row>{row, row});
    EXPECT_EQ(evidence(problem, kLarge, {1.0, -0.5}).fall, kLarge);
}

TEST_F(ResidualTest, Proof)
{
    Quadratic problem = crossed();
    EXPECT_EQ(evidence(problem, 3.0, {-1.0, 1.0}).proof(), Proof::Local);
    EXPECT_EQ(evidence(problem, 1.0, {0.0, 1.0}).proof(), Proof::Local);
    EXPECT_EQ(evidence(problem, 3.0, {0.0, 1.0}).proof(), Proof::Open);
    EXPECT_EQ(evidence(problem, 5.0, {0.0, 1.0}).proof(), Proof::Local);
    const Real spare = allowance(5.0);
    EXPECT_EQ(evidence(problem, 2.5 - 0.25 * spare, {0.0, 1.0}).proof(), Proof::Open);
    EXPECT_EQ(evidence(problem, 2.5 - spare, {0.0, 1.0}).proof(), Proof::Local);
}

TEST_F(ResidualTest, Unsupported)
{
    Quadratic problem = separated();
    EXPECT_TRUE(std::isnan(share(problem, {.x = {0.75}, .rows = {-1.0}, .bounds = {0.0}})));
    EXPECT_TRUE(std::isnan(share(problem, {.x = {0.75}, .rows = {0.0}, .bounds = {0.0}})));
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
    expect_zero(residuals.gaps);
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
        Iterate iterate = blank(built);
        iterate.x[0] = built.relaxed().x.upper[0];
        iterate.w[0] = 2.0 * bound - iterate.x[0];
        const Run result = run(built, iterate, 0.0);
        const Lookup lookup(options);
        EXPECT_GT(iterate.x[0], bound);
        EXPECT_EQ(Feasibility(lookup).check(result.record).verdict, Verdict::Passed);
        EXPECT_EQ(Stationarity(lookup).check(result.record).verdict, Verdict::Passed);
        EXPECT_EQ(Complementarity(lookup).check(result.record).verdict, Verdict::Passed);
    }
}

TEST_F(ResidualTest, Gaps)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Run result = run(built, solution(built), 0.25);
    const std::vector<Real> &gaps = result.residuals.gaps;
    ASSERT_EQ(gaps.size(), 7U);
    EXPECT_NEAR(gaps[0], 2.0 * 1e-8 - 0.25, kRounding);
    EXPECT_NEAR(gaps[1], 0.5 * 1e-8 - 0.25, kRounding);
    EXPECT_NEAR(gaps[2], -0.25, kRounding);
    EXPECT_NEAR(gaps[3], 0.7 * 1e-8 - 0.25, kRounding);
    EXPECT_NEAR(gaps[4], -0.25, kRounding);
    EXPECT_NEAR(gaps[5], -0.25, kRounding);
    EXPECT_NEAR(gaps[6], -0.25, kRounding);
}

TEST_F(ResidualTest, Sum)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.x[0] -= 1e-3;
    iterate.x[2] += 2e-3;
    const Run result = run(built, iterate, 0.25);
    EXPECT_NEAR(*result.record.gap, 0.5 * 1e-3 + 2.0 * 2e-3, kRounding);
    EXPECT_NEAR(result.record.missed.total, 0.7 * 2e-3 + 1.5 * 1e-3, kRounding);
    EXPECT_NEAR(result.record.missed.largest, 0.7 * 2e-3, kRounding);
    EXPECT_EQ(*result.record.scales.objective, result.values.objective);
    EXPECT_EQ(result.record.pairs, 7);
}

TEST_F(ResidualTest, HeldGap)
{
    Quadratic problem = known();
    Form built = form(problem);
    run(built, solution(built), 0.25);
    EXPECT_NEAR(recorder->held_gap(), (2.0 + 0.5 + 0.7) * 1e-8, kRounding);
}

TEST_F(ResidualTest, Priced)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.x[0] += 1e-3;
    const Run result = run(built, iterate, 0.0);
    EXPECT_EQ(recorder->net().x, (std::vector<Real>{-0.5, 0.0, 2.0}));
    EXPECT_EQ(recorder->net().s, (std::vector<Real>{0.7, 0.0, 0.0}));
    EXPECT_NEAR(result.record.missed.total, (0.5 + 1.5) * 1e-3, kRounding);
    Iterate prices = iterate;
    prices.w[1] *= 2.0;
    prices.lambda[0] *= 2.0;
    const Gaps gaps = recorder->priced(prices);
    EXPECT_EQ(recorder->net().x[0], -0.5);
    EXPECT_NEAR(gaps.missed.total, 2.0 * (0.5 + 1.5) * 1e-3, kRounding);
}

TEST_F(ResidualTest, Sign)
{
    Quadratic problem = known();
    Form built = form(problem);
    Iterate iterate = solution(built);
    iterate.w[0] = 3.0;
    iterate.w[1] = 3.5;
    iterate.w[4] = 4.0;
    iterate.w[5] = 6.0;
    const Run result = run(built, iterate, 0.0);
    EXPECT_NEAR(result.residuals.dual.x[0], 3.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.x[2], -1.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.s[0], 4.0, kRounding);
    EXPECT_NEAR(result.residuals.dual.s[1], 6.0, kRounding);
    EXPECT_NEAR(result.residuals.gaps[4], (4.7 + 5e-8) * 4.0, kRounding);
    EXPECT_NEAR(result.residuals.gaps[5], (2.3 + 3e-8) * 6.0, kRounding);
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
    iterate.w[1] = -0.5;
    const Run result = run(built, iterate, 0.0);
    EXPECT_DOUBLE_EQ(*result.record.scales.gradient, 2.2);
    const Multipliers &multipliers = *result.record.scales.multipliers;
    EXPECT_EQ(held(multipliers.rows), (std::vector<Real>{-1.5, 0.7, 0.0, 0.0}));
    EXPECT_EQ(held(multipliers.bounds), (std::vector<Real>{2.0, -0.5, 0.0, 0.7, 0.0, 0.0, 0.0}));
}

TEST_F(ResidualTest, Ray)
{
    Quadratic problem = separated();
    Form built = form(problem);
    const Real row = kWeight * (2.0 - 0.75 - allowance(2.0));
    const Real variable = (kWeight - 1.0) * (0.75 - 1.0 - allowance(1.0));
    Iterate iterate = blank(built);
    iterate.x = {0.75};
    iterate.s = {2.5};
    iterate.lambda = {kWeight};
    for (const Real slack : {kWeight, 3.0 * kWeight, 0.0})
    {
        iterate.w = {1.0, kWeight, slack};
        const Run result = run(built, iterate, 0.0);
        ASSERT_TRUE(result.record.ray) << slack;
        EXPECT_NEAR(result.record.ray->residual, 1.0, kRounding) << slack;
        EXPECT_NEAR(result.record.ray->support, row + variable, 1e-9) << slack;
        EXPECT_EQ(result.record.ray->extent, 0.75) << slack;
        EXPECT_EQ(result.record.ray->magnitude, kWeight) << slack;
        iterate.w[0] = 0.0;
        EXPECT_NEAR(run(built, iterate, 0.0).record.ray->residual, 0.0, kRounding) << slack;
    }
}

TEST_F(ResidualTest, Coefficient)
{
    Quadratic problem = separated(kLarge);
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {0.75};
    iterate.s = {2.5};
    iterate.lambda = {1.0};
    iterate.w = {0.0, kLarge, 1.25};
    const Run result = run(built, iterate, 0.0);
    ASSERT_TRUE(result.record.ray);
    EXPECT_EQ(result.residuals.dual.s[0], -0.25);
    EXPECT_EQ(result.record.ray->residual, 0.0);
}

TEST_F(ResidualTest, Sides)
{
    struct Side
    {
        Real row;
        std::vector<Real> w;
        Real support;
    };
    const Side lower{.row = kWeight,
                     .w = {0.0, kWeight, 0.0, 0.0},
                     .support = kWeight * (2.0 - 1.0 - allowance(2.0) - allowance(1.0))};
    const Side upper{.row = -kWeight,
                     .w = {kWeight, 0.0, 0.0, 0.0},
                     .support = kWeight * (0.0 - 3.0 - allowance(0.0) - allowance(3.0))};
    Quadratic problem = ranged();
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {0.75};
    iterate.s = {2.5};
    for (const Side &side : {lower, upper})
    {
        iterate.lambda = {side.row};
        iterate.w = side.w;
        const Run result = run(built, iterate, 0.0);
        ASSERT_TRUE(result.record.ray) << side.row;
        EXPECT_NEAR(result.record.ray->residual, 0.0, kRounding) << side.row;
        EXPECT_NEAR(result.record.ray->support, side.support, 1e-9) << side.row;
        EXPECT_EQ(result.record.ray->magnitude, kWeight) << side.row;
    }
}

TEST_F(ResidualTest, Wrong)
{
    Quadratic problem = separated();
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {0.75};
    iterate.s = {2.5};
    iterate.lambda = {-kWeight};
    iterate.w = {0.0, 0.0, kWeight};
    const Run result = run(built, iterate, 0.0);
    ASSERT_TRUE(result.record.ray);
    EXPECT_EQ(result.record.ray->support, 0.0);
    EXPECT_EQ(result.record.ray->residual, 0.0);
    EXPECT_EQ(result.record.ray->magnitude, 0.0);
}

TEST_F(ResidualTest, Mixed)
{
    Quadratic problem = crossed();
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {3.0};
    iterate.s = {5.5};
    iterate.lambda = {-kWeight, kWeight};
    const Run result = run(built, iterate, 0.0);
    ASSERT_TRUE(result.record.ray);
    EXPECT_NEAR(result.record.ray->residual, 0.0, kRounding);
    const Real charge = allowance(2.0) + allowance(5.0);
    EXPECT_NEAR(result.record.ray->support, kWeight * (5.0 - 2.0 - charge), 1e-9);
    EXPECT_EQ(result.record.ray->extent, 3.0);
    EXPECT_EQ(result.record.ray->magnitude, kWeight);
}

TEST_F(ResidualTest, Loosened)
{
    Quadratic problem = unbounded(1.0);
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {2.0 + 1e-6};
    iterate.lambda = {1e5};
    const Run before = run(built, iterate, 0.0);
    ASSERT_TRUE(
        built.loosen(iterate.x, before.values.rows, iterate.s, Tolerances(Lookup(options))));
    const Run after = run(built, iterate, 0.0);
    EXPECT_NEAR(before.residuals.primal[0], 1e-6, kRounding);
    EXPECT_EQ(after.residuals.primal[0], 0.0);
    EXPECT_EQ((*after.record.rows)[0].lower, 2.0);
    EXPECT_EQ((*after.record.rows)[0].value, iterate.x[0]);
    ASSERT_TRUE(before.record.ray && after.record.ray);
    const Real charge = iterate.lambda[0] * allowance(2.0);
    EXPECT_NEAR(before.record.ray->support, -0.1 - charge, 1e-9);
    EXPECT_NEAR(after.record.ray->support, before.record.ray->support, 1e-9);
}

TEST_F(ResidualTest, Within)
{
    constexpr Real kOwn = 0.1;
    for (const Real lower : {1.15, 1.5})
    {
        Quadratic problem = banded(lower, {.absolute = kOwn, .relative = 0.0});
        Form built = form(problem);
        Iterate iterate = blank(built);
        iterate.x = {0.75};
        iterate.s = {2.0};
        iterate.lambda = {kWeight};
        iterate.w = {0.0, kWeight, 0.0};
        const Run result = run(built, iterate, 0.0);
        ASSERT_TRUE(result.record.ray) << lower;
        const Real support = result.record.ray->support;
        EXPECT_NEAR(support, kWeight * (lower - 1.0 - 2.0 * kOwn), 1e-9) << lower;
        EXPECT_EQ(support > 0.0, lower > 1.0 + 2.0 * kOwn) << lower;
    }
}

TEST_F(ResidualTest, Kept)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = 2.0}};
    Quadratic problem{{.linear = {1.0}, .quadratic = {}}, variables, {}};
    Form built = form(problem);
    Iterate iterate = blank(built);
    iterate.x = {2.0 + 1e-8};
    const Run before = run(built, iterate, 0.0);
    ASSERT_TRUE(
        built.loosen(iterate.x, before.values.rows, iterate.s, Tolerances(Lookup(options))));
    EXPECT_GT(built.relaxed().x.upper[0], iterate.x[0]);
    const Run after = run(built, iterate, 0.0);
    EXPECT_EQ((*after.record.bounds)[0].upper, 2.0);
    EXPECT_EQ((*after.record.bounds)[0].value, iterate.x[0]);
}

TEST_F(ResidualTest, Magnitude)
{
    for (const Real coefficient : {4.0, 0.25})
    {
        for (const Real rows : {2e5, 5e4})
        {
            Quadratic problem = separated(coefficient);
            Form built = form(problem);
            Iterate iterate = blank(built);
            iterate.x = {0.75};
            iterate.s = {2.5};
            iterate.lambda = {rows};
            iterate.w = {0.0, kWeight, 8.0 * rows};
            const Real expected = (std::max)(coefficient, 1.0) * (std::max)(rows, kWeight);
            const Run result = run(built, iterate, 0.0);
            ASSERT_TRUE(result.record.ray) << coefficient << ' ' << rows;
            EXPECT_EQ(result.record.ray->magnitude, expected) << coefficient << ' ' << rows;
        }
    }
    Quadratic problem = unbounded(0.25);
    Form built = form(problem);
    Iterate iterate = blank(built);
    ASSERT_TRUE(iterate.w.empty());
    iterate.x = {8.0};
    iterate.lambda = {4.0};
    const Run result = run(built, iterate, 0.0);
    ASSERT_TRUE(result.record.ray);
    EXPECT_EQ(result.record.ray->magnitude, 1.0);
}

TEST_F(ResidualTest, Curved)
{
    Quadratic problem = known();
    Form built = form(problem);
    EXPECT_FALSE(run(built, solution(built), 0.0).record.ray);
}

TEST_F(ResidualTest, Empty)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    Quadratic problem({.linear = {-3.0}, .quadratic = {}}, variables, {});
    Form built = form(problem);
    const Run result = run(built, blank(built), 0.0);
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
    EXPECT_EQ(result.residuals.gaps[1], 0.0);
    EXPECT_EQ(result.residuals.gaps[3], 0.0);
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
    iterate.w[1] = kNan;
    const Run result = run(built, iterate, 0.0);
    EXPECT_TRUE(std::isnan(result.residuals.dual.x[0]));
    EXPECT_TRUE(std::isnan(result.residuals.gaps[1]));
    EXPECT_TRUE(std::isnan(*result.record.stationarity));
    EXPECT_TRUE(std::isnan(*result.record.complementarity));
    EXPECT_TRUE(std::isnan(*result.record.scales.gradient));
    const Band band{.absolute = 1e-3, .relative = 1e-6};
    EXPECT_TRUE(std::isnan(scaled_by(0.0, 1.0, *result.record.scales.multipliers, band).scale));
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
        Iterate iterate = blank(built);
        iterate.lambda[0] = lambda;
        const Run result = run(built, iterate, 0.0);
        EXPECT_EQ(*result.record.stationarity, 0.0);
        EXPECT_EQ(Stationarity(Lookup(options)).check(result.record).verdict, Verdict::Failed);
        EXPECT_EQ(Complementarity(Lookup(options)).check(result.record).verdict, Verdict::Passed);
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

TEST_F(ResidualTest, Theta)
{
    Quadratic problem = known();
    const Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    const std::vector<Real> weights(violation.weights().begin(), violation.weights().end());
    ASSERT_EQ(weights.size(), 4U);
    EXPECT_DOUBLE_EQ(weights[0], 2e-6);
    EXPECT_DOUBLE_EQ(weights[1], 1e-6);
    EXPECT_DOUBLE_EQ(weights[2], 3e-6);
    EXPECT_DOUBLE_EQ(weights[3], 1e-3);
    const std::vector<Real> primal{2e-6, -3e-6, 0.0, -1e-3};
    EXPECT_DOUBLE_EQ(violation.norm(primal), 5.0);
}

TEST_F(ResidualTest, Slope)
{
    Quadratic problem = known();
    Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    const Run result = run(built, solution(built), 0.0);
    Iterate direction = blank(built);
    direction.x = {1.0, 2.0, 3.0};
    direction.s = {0.5, 7.0, 0.2};
    const std::vector<Real> primal{2e-6, -3e-6, 0.0, -1e-3};
    std::vector<Real> change(4);
    const Real slope = violation.slope(built, result.values, direction, primal, change);
    EXPECT_NEAR(slope, 1.5e6 + 1.5e6 + 1e6 - 3e3, 1e-6);
}

TEST_F(ResidualTest, Price)
{
    Quadratic problem = known();
    const Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    EXPECT_EQ(violation.price(std::vector<Real>(4, 0.0)), 0.0);
    EXPECT_DOUBLE_EQ(violation.price(std::vector<Real>{1.0, -4.0, 0.0, 2e-3}), 4e-6);
    EXPECT_DOUBLE_EQ(violation.price(std::vector<Real>{0.0, 0.0, 0.0, -1.0}), 1e-3);
}

TEST_F(ResidualTest, Ranged)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = -5.0, .upper = 0.3}},
        {.function = {.linear = {1.0}, .quadratic = {}},
         .bound = {.lower = -kInfinity, .upper = kInfinity}}};
    Quadratic problem({.linear = {0.0}, .quadratic = {}}, variables, rows);
    const Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    ASSERT_EQ(violation.weights().size(), 2U);
    EXPECT_DOUBLE_EQ(violation.weights()[0], 1e-6);
    EXPECT_DOUBLE_EQ(violation.weights()[1], 1e-6);
}

TEST_F(ResidualTest, Exact)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0}, .quadratic = {}}, .bound = {.lower = 1.0, .upper = 1.0}},
        {.function = {.linear = {1.0}, .quadratic = {}},
         .bound = {.lower = 0.0, .upper = 2.0, .own = {.absolute = 0.0, .relative = 0.0}}}};
    Quadratic problem({.linear = {0.0}, .quadratic = {}}, variables, rows);
    const Form built = form(problem);
    options.set_double(Option::FeasAbs, 0.0);
    options.set_double(Option::FeasRel, 0.0);
    const Violation violation(built, Tolerances(Lookup(options)));
    EXPECT_EQ(violation.norm(std::vector<Real>{0.0, 0.0}), 0.0);
    const Real theta = violation.norm(std::vector<Real>{1.0, -2.0});
    EXPECT_TRUE(std::isfinite(theta));
    EXPECT_GT(theta, 0.0);
}

TEST_F(ResidualTest, Noise)
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{{.function = {.linear = {2.0, -3.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 5.0}},
                                {.function = {.linear = {1.0, 0.0}, .quadratic = {}},
                                 .bound = {.lower = -0.5, .upper = -0.5}}};
    Quadratic problem({.linear = {0.0, 0.0}, .quadratic = {}}, variables, rows);
    Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    Iterate iterate = blank(built);
    iterate.x = {-1.0, 2.0};
    iterate.s = {-4.0};
    const Run result = run(built, iterate, 0.0);
    std::vector<Real> magnitudes(2);
    const Real noise = violation.noise(built, result.values, iterate, magnitudes);
    const std::span<const Real> weights = violation.weights();
    EXPECT_DOUBLE_EQ(noise, kEpsilon * (20.0 / weights[0] + 2.5 / weights[1]));
}

TEST_F(ResidualTest, Floor)
{
    Quadratic problem = boxed();
    Form built = form(problem);
    const Residuals noise = noise_of(built, boxed_iterate(built));
    EXPECT_DOUBLE_EQ(noise.dual.x[0], kEpsilon * (0.5 + 5.75 + 3.0 + 4.0));
    EXPECT_DOUBLE_EQ(noise.dual.x[1], kEpsilon * (7.0 + 4.5));
    EXPECT_DOUBLE_EQ(noise.dual.s[0], kEpsilon * (1.5 + 0.875));
    EXPECT_DOUBLE_EQ(noise.primal[0], kEpsilon * (3.0 + 4.0 + 6.0 + 3.0));
    EXPECT_DOUBLE_EQ(noise.primal[1], kEpsilon * (3.0 + 0.5 + 3.0));
}

TEST_F(ResidualTest, Rounding)
{
    Quadratic problem = boxed();
    Form built = form(problem);
    const Iterate iterate = boxed_iterate(built);
    const Residuals noise = noise_of(built, iterate);
    options.set_double(Option::FdNoise, 0x1p-20);
    const Residuals rounding = rounding_of(built, iterate);
    EXPECT_EQ(rounding.dual.x, noise.dual.x);
    EXPECT_EQ(rounding.dual.s, noise.dual.s);
    EXPECT_EQ(rounding.primal, noise.primal);
    EXPECT_NEAR(rounding.gaps[0] / kEpsilon, 0.25 * (1.0 + 4.0), 1e-6);
    EXPECT_NEAR(rounding.gaps[1] / kEpsilon, 6.0 * (4.0 + 1.0), 1e-6);
    EXPECT_NE(noise_of(built, iterate).primal, noise.primal);
}

TEST_F(ResidualTest, Beyond)
{
    Quadratic problem = boxed();
    Form built = form(problem);
    const Run result = run(built, boxed_iterate(built), 0.0);
    Residuals rounding(built.counts(), blocks->size());
    const Record &record = result.record;
    const Record same = recorder->beyond(record, result.residuals, rounding);
    EXPECT_EQ(same.stationarity, record.stationarity);
    EXPECT_EQ(same.complementarity, record.complementarity);
    EXPECT_EQ(same.charge, record.charge);
    EXPECT_EQ((*same.rows)[1].value, 3.0);
    rounding.primal = {1e3, 1.5};
    std::ranges::fill(rounding.dual.x, 1e3);
    std::ranges::fill(rounding.dual.s, 1e3);
    std::ranges::fill(rounding.gaps, 1e3);
    const Record rounded = recorder->beyond(record, result.residuals, rounding);
    EXPECT_EQ(rounded.stationarity, 0.0);
    EXPECT_EQ(rounded.complementarity, 0.0);
    EXPECT_EQ(rounded.charge, 0.0);
    EXPECT_EQ((*rounded.rows)[0].value, 3.0);
    EXPECT_EQ((*rounded.rows)[1].value, 1.5);
    rounding.primal[1] = 10.0;
    const Record inside = recorder->beyond(record, result.residuals, rounding);
    EXPECT_EQ((*inside.rows)[1].value, -0.5);
}

TEST_F(ResidualTest, Near)
{
    Quadratic problem = boxed();
    Form built = form(problem);
    run(built, boxed_iterate(built), 0.0);
    EXPECT_FALSE(recorder->within(std::vector<Real>{0.0, 3.0}));
    EXPECT_FALSE(recorder->within(std::vector<Real>{3.5, 0.0}));
    EXPECT_TRUE(recorder->within(std::vector<Real>{0.0, 3.5}));
}

TEST_F(ResidualTest, FloorOverflow)
{
    Quadratic problem = boxed();
    Form built = form(problem);
    Iterate iterate = boxed_iterate(built);
    iterate.lambda[1] = kInfinity;
    iterate.s[0] = kNan;
    const Residuals noise = noise_of(built, iterate);
    EXPECT_EQ(noise.dual.x[0], 0.0);
    EXPECT_EQ(noise.primal[0], 0.0);
    EXPECT_DOUBLE_EQ(noise.primal[1], kEpsilon * 6.5);
}

TEST_F(ResidualTest, FloorEmpty)
{
    Quadratic problem({.linear = {}, .quadratic = {}}, {}, {});
    Form built = form(problem);
    const Residuals noise = noise_of(built, blank(built));
    EXPECT_TRUE(noise.dual.x.empty());
    EXPECT_TRUE(noise.dual.s.empty());
    EXPECT_TRUE(noise.primal.empty());
}

TEST_F(ResidualTest, Cancel)
{
    const std::vector<Bound> variables(3, {.lower = -kInfinity, .upper = kInfinity});
    const std::vector<Row> rows{{.function = {.linear = {kLarge, -kLarge, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    Quadratic problem({.linear = {0.0, 0.0, 0.0}, .quadratic = {}}, variables, rows);
    Form built = form(problem);
    const Violation violation(built, Tolerances(Lookup(options)));
    std::vector<Real> magnitudes(1);
    std::vector<Real> residual(1);
    Iterate iterate = blank(built);
    iterate.x = {1.0, 1.0, 1.0};
    const Run center = run(built, iterate, 0.0);
    primal(built, center.values.rows, iterate.s, residual);
    const Noisy reference{.value = violation.norm(residual),
                          .noise = violation.noise(built, center.values, iterate, magnitudes)};
    Real spread = 0.0;
    for (std::size_t code = 0; code < 27; ++code)
    {
        Iterate moved = blank(built);
        moved.x = nudged(code);
        const Run result = run(built, moved, 0.0);
        primal(built, result.values.rows, moved.s, residual);
        const Noisy theta{.value = violation.norm(residual),
                          .noise = violation.noise(built, result.values, moved, magnitudes)};
        EXPECT_FALSE(Tolerances::exceeds(theta, reference));
        EXPECT_FALSE(Tolerances::exceeds(reference, theta));
        spread = (std::max)(spread, std::abs(theta.value - reference.value));
    }
    EXPECT_GT(spread, 0.25 * reference.noise);
}

TEST_F(ResidualTest, Largest)
{
    EXPECT_EQ(stationarity_of({.x = {}, .s = {}}), 0.0);
    EXPECT_EQ(stationarity_of({.x = {1.0, -3.0}, .s = {2.0}}), 3.0);
    EXPECT_EQ(stationarity_of({.x = {1.0}, .s = {-4.0, 2.0}}), 4.0);
    EXPECT_EQ(stationarity_of({.x = {-kInfinity}, .s = {1.0}}), kInfinity);
    EXPECT_TRUE(std::isnan(stationarity_of({.x = {kNan}, .s = {1.0}})));
    EXPECT_TRUE(std::isnan(stationarity_of({.x = {1.0}, .s = {kNan}})));
}

TEST_F(ResidualTest, Sizes)
{
    Quadratic problem = known();
    const Form built = form(problem);
    const Residuals residuals(built.counts(), Blocks(built).size());
    EXPECT_EQ(residuals.dual.x.size(), 3U);
    EXPECT_EQ(residuals.dual.s.size(), 3U);
    EXPECT_EQ(residuals.primal.size(), 4U);
    EXPECT_EQ(residuals.scratch.size(), 7U);
    EXPECT_EQ(residuals.gaps.size(), 7U);
}
