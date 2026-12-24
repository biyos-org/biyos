#include "adapted.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Checking;
using biyos::Claim;
using biyos::Complement;
using biyos::Env;
using biyos::Evaluation;
using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::Routine;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::solver::Point;
using biyos::solver::nlp::Problem;
using biyos::solver::nlp::Recheck;
using biyos::stopping::check_of;
using biyos::stopping::Entry;
using biyos::stopping::fills_of;
using biyos::stopping::final_slots_of;
using biyos::stopping::kComplementarity;
using biyos::stopping::kStrong;
using biyos::stopping::Policy;
using biyos::stopping::Report;
using biyos::stopping::Verdict;
using biyos::test::adapted;
using biyos::test::continuous;
using biyos::test::measured;

using Coefficients = std::array<Real, 3>;

constexpr std::array kScales{1e-8, 1e-6, 1e-3, 1.0, 1e3, 1e6, 1e8};
constexpr std::array kPresets{Stopping::Kkt, Stopping::Gap};
constexpr Real kNoise = 1e-7;
constexpr Real kFall = -0.5;
constexpr Real kSlope = 1e6;
constexpr Real kNear = 7e-7;
constexpr std::size_t kLifted = 5;

struct Linear
{
    Coefficients a;
    Coefficients b;
    Coefficients objective;
};

struct Calls
{
    Index values;
    Index jacobians;
};

void add_terms(const Coefficients &row, std::vector<LinearTerm> &terms, std::vector<Offset> &starts)
{
    for (std::size_t j = 0; j < row.size(); ++j)
    {
        terms.push_back({.variable = static_cast<Index>(j), .coefficient = row[j]});
    }
    starts.push_back(static_cast<Offset>(terms.size()));
}

Model complemented(const Linear &linear, ObjectiveSense sense = ObjectiveSense::Minimize)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity),
                                   continuous(0.0, 0.0)});
    std::vector<LinearTerm> terms;
    std::vector<Offset> starts{0};
    for (const Coefficients &row : {linear.a, linear.b, linear.objective})
    {
        add_terms(row, terms, starts);
    }
    model.add_functions(std::array{0.0, 0.0, 0.0}, starts, std::move(terms));
    model.add_complements(
        std::array{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    biyos::test::add_objective(model, 2, sense);
    return model;
}

Model held(Real slope, ObjectiveSense sense = ObjectiveSense::Minimize)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 1, 2, 3},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = slope}});
    model.add_complements(
        std::array{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    biyos::test::add_objective(model, 2, sense);
    return model;
}

Point held_at(Real side, Real b)
{
    return {.x = {side, b, b}, .rows = {0.0}, .bounds = {0.0, 0.0, 0.0}};
}

Point origin(Real a, Real b)
{
    return {.x = std::vector<Real>(kLifted, 0.0),
            .rows = {a, b},
            .bounds = std::vector<Real>(kLifted, 0.0)};
}

int counted_value(const Request &request, std::span<Real> out, void *data)
{
    ++static_cast<Calls *>(data)->values;
    out[0] = kSlope * request.x[0];
    return 0;
}

int counted_slope(const Request &, std::span<Real> out, void *data)
{
    ++static_cast<Calls *>(data)->jacobians;
    out[0] = kSlope;
    return 0;
}

int undefined_slope(const Request &, std::span<Real> out, void *)
{
    out[0] = std::numeric_limits<Real>::quiet_NaN();
    return 0;
}

int product_value(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[0] * request.x[1];
    return 0;
}

int product_slope(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[1];
    out[1] = request.x[0];
    return 0;
}

Model multiplied()
{
    Model model = complemented({.a = {}, .b = {0.0, 0.0, 1.0}, .objective = {-kNoise, 0.0, 0.0}});
    const std::array<Index, 1> functions{0};
    const std::array<Index, 2> rows{0, 0};
    const std::array<Index, 2> columns{0, 1};
    const Index callback = model.add_callback(functions, nullptr);
    model.set_callback_function(callback, product_value);
    model.set_callback_jacobian(callback, rows, columns, product_slope);
    return model;
}

Model counted(Calls *calls, Routine slope = counted_slope)
{
    Model model = complemented({.a = {}, .b = {0.0, 1.0, 0.0}, .objective = {kFall, 0.0, 0.0}});
    const std::array<Index, 1> functions{0};
    const std::array<Index, 1> variables{0};
    const Index callback = model.add_callback(functions, calls);
    model.set_callback_function(callback, counted_value);
    model.set_callback_jacobian(callback, functions, variables, std::move(slope));
    return model;
}

class Checker
{
  public:
    Checker(Env &env, const Model &model, Stopping preset)
        : lookup_(Lookup(env.options()).filled(fills_of(preset))),
          evaluation_(model, env.stream(), env.pool()),
          problem_(adapted(model, evaluation_, lookup_)),
          policy_(env.registry(), lookup_, final_slots_of(preset)),
          recheck_(problem_, measured(model, evaluation_, lookup_))
    {
    }

    const Report &verify(const Point &point, Timing timing)
    {
        return recheck_.verify(point, policy_, timing);
    }

  private:
    Lookup lookup_;
    Evaluation evaluation_;
    Problem problem_;
    Policy policy_;
    Recheck recheck_;
};

class MeasureTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Report verify(const Model &model, const Point &point, Stopping preset)
    {
        Checker checker(env, model, preset);
        return checker.verify(point, timing);
    }

    void expect_refused(const Model &model, const Point &point, Stopping preset)
    {
        const Report report = verify(model, point, preset);
        EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Failed);
        EXPECT_EQ(report.claim, Claim::None);
    }

    void expect_local(const Model &model, const Point &point)
    {
        const Report report = verify(model, point, Stopping::Kkt);
        EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Passed);
        EXPECT_EQ(report.claim, Claim::Local);
    }

    Env env;
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(MeasureTest, Scaled)
{
    for (const Stopping preset : kPresets)
    {
        for (const Real k : kScales)
        {
            SCOPED_TRACE(k);
            const Model model = complemented(
                {.a = {k, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {kFall, 0.0, 0.0}});
            expect_refused(model, origin(kFall / k, 0.0), preset);
        }
    }
}

TEST_F(MeasureTest, Second)
{
    for (const Stopping preset : kPresets)
    {
        for (const Real k : kScales)
        {
            SCOPED_TRACE(k);
            const Model model = complemented(
                {.a = {1.0, 0.0, 0.0}, .b = {0.0, k, 0.0}, .objective = {0.0, kFall, 0.0}});
            expect_refused(model, origin(0.0, kFall / k), preset);
        }
    }
}

TEST_F(MeasureTest, Steep)
{
    const std::span<const Real> grown = std::span(kScales).subspan(3);
    for (const Stopping preset : kPresets)
    {
        for (const Real k : grown)
        {
            SCOPED_TRACE(k);
            const Model model = complemented(
                {.a = {k, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {kFall * k, 0.0, 0.0}});
            expect_refused(model, origin(kFall, 0.0), preset);
        }
    }
}

TEST_F(MeasureTest, Maximised)
{
    for (const Stopping preset : kPresets)
    {
        for (const Real k : kScales)
        {
            SCOPED_TRACE(k);
            const Model model = complemented(
                {.a = {k, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {-kFall, 0.0, 0.0}},
                ObjectiveSense::Maximize);
            expect_refused(model, origin(kFall / k, 0.0), preset);
        }
    }
}

TEST_F(MeasureTest, Noisy)
{
    for (const Real k : kScales)
    {
        SCOPED_TRACE(k);
        const Model model = complemented(
            {.a = {k, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {-kNoise, 0.0, 0.0}});
        const Point point = origin(-kNoise / k, 0.0);
        expect_local(model, point);
        expect_refused(model, point, Stopping::Gap);
    }
}

TEST_F(MeasureTest, Fixed)
{
    const Coefficients a{1e-3, 0.0, kSlope};
    const Model model =
        complemented({.a = a, .b = {0.0, 1.0, 0.0}, .objective = {-kNoise, 0.0, 0.0}});
    Point point = origin(-kNoise / a[0], 0.0);
    point.bounds[2] = kSlope * kNoise / a[0];
    expect_local(model, point);
}

TEST_F(MeasureTest, Pinned)
{
    const Model model =
        complemented({.a = {1.0, 0.0, 0.0}, .b = {0.0, 0.0, 1.0}, .objective = {1.0, 0.0, 0.0}});
    Point point = origin(1.0, kFall);
    point.bounds[2] = -kFall;
    expect_local(model, point);
}

TEST_F(MeasureTest, Decreasing)
{
    for (const Stopping preset : kPresets)
    {
        for (const Real k : kScales)
        {
            SCOPED_TRACE(k);
            const Model model = complemented(
                {.a = {-k, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {-kFall, 0.0, 0.0}});
            expect_refused(model, origin(kFall / k, 0.0), preset);
        }
    }
}

TEST_F(MeasureTest, Spread)
{
    const Model model = complemented(
        {.a = {1.0, 1.0, 0.0}, .b = {0.0, 0.0, 1.0}, .objective = {-kNear, -kNear, 0.0}});
    expect_local(model, origin(-kNear, 0.0));
}

TEST_F(MeasureTest, Repeated)
{
    const Model model = multiplied();
    Checker checker(env, model, Stopping::Kkt);
    for (const Real slope : {kSlope, 1.0})
    {
        SCOPED_TRACE(slope);
        Point point = origin(-kNoise / slope, 0.0);
        point.x[1] = slope;
        const Report &report = checker.verify(point, timing);
        EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Passed);
        EXPECT_EQ(report.claim, Claim::Local);
    }
}

TEST_F(MeasureTest, Held)
{
    for (const Stopping preset : kPresets)
    {
        expect_refused(held(kFall), held_at(0.0, 0.0), preset);
        expect_refused(held(-kFall, ObjectiveSense::Maximize), held_at(0.0, 0.0), preset);
    }
}

TEST_F(MeasureTest, Open)
{
    for (const Stopping preset : kPresets)
    {
        const Report report = verify(held(kFall), held_at(1.0, 0.0), preset);
        EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Failed);
        EXPECT_EQ(report.claim, Claim::None);
    }
}

TEST_F(MeasureTest, Moved)
{
    const Model model = held(-kFall);
    Point point = held_at(0.0, 1.0);
    expect_local(model, point);
    point.bounds[0] = -kFall;
    expect_local(model, point);
}

TEST_F(MeasureTest, HandOver)
{
    const Model model = held(-kFall);
    Lookup lookup(env.options());
    Evaluation evaluation(model, env.stream(), env.pool());
    const biyos::solver::mpcc::Measure measure = measured(model, evaluation, lookup);
    const Entry record{.value = 0.0, .lower = 0.0, .upper = kInfinity, .own = {}};
    const Entry raised{.value = 0.0, .lower = 1.0, .upper = kInfinity, .own = {}};
    const Entry capped{.value = 0.0, .lower = 0.0, .upper = 1.0, .own = {}};
    std::vector<Real> multipliers{-kFall, 1.0, 0.0};
    measure.hand_over(std::array{record, record, record}, multipliers);
    EXPECT_EQ(multipliers, (std::vector<Real>{0.0, 1.0, 0.0}));
    multipliers[0] = -kFall;
    measure.hand_over(std::array{raised, record, record}, multipliers);
    EXPECT_EQ(multipliers, (std::vector<Real>{-kFall, 1.0, 0.0}));
    multipliers[0] = kFall;
    measure.hand_over(std::array{capped, record, record}, multipliers);
    EXPECT_EQ(multipliers, (std::vector<Real>{kFall, 1.0, 0.0}));
}

TEST_F(MeasureTest, Complementarity)
{
    const Model model = complemented(
        {.a = {kSlope, 0.0, 0.0}, .b = {0.0, 1.0, 0.0}, .objective = {kNoise * kSlope, 0.0, 0.0}});
    Point point = origin(kNoise, 0.0);
    point.x[0] = 1.0 / kSlope;
    const Report report = verify(model, point, Stopping::Kkt);
    EXPECT_EQ(check_of(report, kComplementarity).verdict, Verdict::Passed);
}

TEST_F(MeasureTest, Evaluations)
{
    Calls calls{.values = 0, .jacobians = 0};
    const Model model = counted(&calls);
    Checker checker(env, model, Stopping::Kkt);
    const Calls before = calls;
    const Report &report = checker.verify(origin(kFall / kSlope, 0.0), timing);
    EXPECT_EQ(check_of(report, kStrong).verdict, Verdict::Failed);
    EXPECT_EQ(calls.values - before.values, 2);
    EXPECT_EQ(calls.jacobians - before.jacobians, 1);
}

TEST_F(MeasureTest, Undefined)
{
    env.options().set_int(Option::Checking, static_cast<int>(Checking::None));
    Calls calls{.values = 0, .jacobians = 0};
    const Model model = counted(&calls, undefined_slope);
    for (const Stopping preset : kPresets)
    {
        expect_refused(model, origin(0.0, 0.0), preset);
    }
}
