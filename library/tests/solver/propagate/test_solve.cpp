#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "equilibrium.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::ResultStatus;
using biyos::Stopping;
using biyos::TerminationStatus;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::solver::Result;
using biyos::test::continuous;
using biyos::test::Equilibrium;
using biyos::test::model_of;
using biyos::test::Row;
using biyos::test::variable;

using Reals = std::vector<Real>;
using Texts = std::multiset<std::string, std::less<>>;

constexpr std::string_view kPropagation = "propagate/fbbt";
constexpr std::string_view kPresolve = "presolve/reduce";
constexpr std::string_view kIteration = "ipm/";
constexpr std::string_view kRowProof = "propagate/constraint 0 proves the box empty";
constexpr std::string_view kColumnProof = "propagate/variable 0 proves the box empty";
constexpr std::string_view kPresolveProof =
    "presolve/constraint 0 cannot be met, so the model is infeasible";
constexpr Real kKept = 1.5;
constexpr Real kProved = 3.0;

Variable free_column()
{
    return continuous(-kInfinity, kInfinity);
}

Variable integer(Real lower, Real upper)
{
    return {.kind = VariableKind::Integer, .lower = lower, .upper = upper};
}

Row inside(Real radius)
{
    return {.function = {.quadratic = {{.row = 0, .column = 0, .coefficient = 1.0},
                                       {.row = 1, .column = 1, .coefficient = 1.0}}},
            .lower = -kInfinity,
            .upper = radius * radius};
}

Row below(Real upper)
{
    return {.function = variable(0), .lower = -kInfinity, .upper = upper};
}

Row above(Real lower)
{
    return {.function = variable(0), .lower = lower, .upper = kInfinity};
}

Equilibrium disc(Real left)
{
    return {.variables = {continuous(left, kInfinity), free_column()},
            .objective = variable(0),
            .rows = {inside(1.0)}};
}

Equilibrium column(const Variable &first, const std::vector<Row> &rows)
{
    return {.variables = {first}, .objective = variable(0), .rows = rows};
}

Equilibrium root_of_two()
{
    const Row square{.function = {.quadratic = {{.row = 0, .column = 0, .coefficient = 1.0}}},
                     .lower = 2.0,
                     .upper = 2.0};
    return column(integer(0.0, 5.0), {square});
}

Equilibrium crossed(Real gap)
{
    return {.variables = {continuous(1.0, 1.0 - gap), continuous(0.0, 1.0)},
            .objective = variable(1)};
}

Equilibrium matched(Real lower, const std::vector<Row> &rows)
{
    return {.variables = {continuous(lower, 2.0), continuous(lower, 2.0)},
            .objective = biyos::test::distance({1.0, 2.0}),
            .rows = rows,
            .relations = {{.function = variable(0), .multiplier = variable(1)}}};
}

int identity(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[0];
    return 0;
}

int one(const Request &, std::span<Real> out, void *)
{
    out[0] = 1.0;
    return 0;
}

Model relayed(const std::vector<Row> &rows)
{
    Model model = model_of(column(continuous(0.0, 1.0), rows));
    const Index function = model.n_functions();
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array<Index, 1> covered{function};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, identity);
    model.set_callback_jacobian(callback, covered, std::array<Index, 1>{0}, one);
    model.add_constraints(
        std::array{biyos::Constraint{.function = function, .lower = 2.0, .upper = kInfinity}});
    return model;
}

Model undefined_row(Real upper)
{
    Model model = model_of(column(continuous(-2.0, -1.0), {{.lower = -kInfinity, .upper = upper}}));
    const Index function = model.constraint(0).function;
    const std::array x{model.add_variable_node(0)};
    const std::array log{model.add_node(BIYOS_OP_LOG, x, {})};
    model.attach_expressions(std::array{function}, log);
    return model;
}

std::vector<Model> solvable()
{
    return {biyos::test::quadratic(ObjectiveSense::Minimize),
            biyos::test::exponential(),
            biyos::test::wave(),
            biyos::test::costly(),
            biyos::test::double_well(),
            model_of(disc(-2.0)),
            model_of(column(integer(0.3, 7.6), {above(2.5)})),
            model_of(matched(0.0, {above(0.5)})),
            model_of(column(continuous(0.0, 1.0), {})),
            model_of(Equilibrium{})};
}

void expect_equal(const Reals &found, const Reals &expected, const char *what)
{
    EXPECT_TRUE(std::ranges::equal(found, expected, identical)) << what;
}

void expect_same(const Result &found, const Result &expected)
{
    EXPECT_EQ(found.termination, expected.termination);
    EXPECT_EQ(found.primal, expected.primal);
    EXPECT_EQ(found.dual, expected.dual);
    EXPECT_EQ(found.claim, expected.claim);
    EXPECT_EQ(found.nodes, expected.nodes);
    EXPECT_TRUE(identical(found.objective, expected.objective));
    EXPECT_TRUE(identical(found.bound, expected.bound));
    expect_equal(found.point.x, expected.point.x, "x");
    expect_equal(found.point.rows, expected.point.rows, "rows");
    expect_equal(found.point.bounds, expected.point.bounds, "bounds");
}

void expect_refuted(const Result &result)
{
    EXPECT_EQ(result.termination, TerminationStatus::Infeasible);
    EXPECT_EQ(result.report.status, TerminationStatus::Infeasible);
    EXPECT_EQ(result.claim, Claim::Global);
    EXPECT_EQ(result.primal, ResultStatus::Infeasible);
    EXPECT_EQ(result.dual, ResultStatus::Unknown);
}

class PropagateTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Span, EventLevel::Info, keep(spans));
        env.events().add_hook(EventKind::Message, EventLevel::Info, keep(messages));
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep(iterations));
    }

    static biyos::Hook keep(Texts &texts)
    {
        return [&texts](const Event &event) { texts.insert(event.module + "/" + event.text); };
    }

    Result solve(const Model &model)
    {
        spans.clear();
        messages.clear();
        iterations.clear();
        biyos::Session session(env);
        session.change() = model;
        return biyos::solver::solve(session);
    }

    Result solve(const Equilibrium &problem) { return solve(model_of(problem)); }

    Result solve_without(const Model &model)
    {
        env.options().set_bool(Option::PropTighten, false);
        const Result result = solve(model);
        EXPECT_FALSE(spans.contains(kPropagation));
        env.options().set_bool(Option::PropTighten, true);
        return result;
    }

    void expect_kept(const Model &model)
    {
        const Result plain = solve_without(model);
        const std::size_t taken = iterations.count(kIteration);
        const Result result = solve(model);
        EXPECT_TRUE(spans.contains(kPropagation));
        EXPECT_TRUE(spans.contains(kPresolve));
        EXPECT_EQ(iterations.count(kIteration), taken);
        expect_same(result, plain);
    }

    Real allowance(Real side) const
    {
        const auto fills = biyos::stopping::fills_of(Stopping::Gap);
        return Tolerances(Lookup(env.options()).filled(fills)).allowance(side, {});
    }

    biyos::Env env;
    Texts spans;
    Texts messages;
    Texts iterations;
};

}

TEST_F(PropagateTest, Point)
{
    const Result result = solve(disc(2.0));
    expect_refuted(result);
    expect_equal(result.point.x, {2.0, 0.0}, "x");
    expect_equal(result.point.rows, {0.0}, "rows");
    expect_equal(result.point.bounds, {0.0, 0.0}, "bounds");
    EXPECT_EQ(result.objective, 2.0);
    EXPECT_EQ(result.bound, kInfinity);
    EXPECT_TRUE(messages.contains(kRowProof));
    EXPECT_FALSE(spans.contains(kPresolve));
    EXPECT_EQ(iterations.count(kIteration), 0U);
}

TEST_F(PropagateTest, Order)
{
    const Model model = model_of(column(continuous(1.0, 1.0), {below(0.5)}));
    const Result result = solve(model);
    expect_refuted(result);
    EXPECT_TRUE(messages.contains(kRowProof));
    EXPECT_FALSE(messages.contains(kPresolveProof));
    const Result plain = solve_without(model);
    EXPECT_FALSE(messages.contains(kRowProof));
    EXPECT_TRUE(messages.contains(kPresolveProof));
    expect_same(result, plain);
}

TEST_F(PropagateTest, Bound)
{
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        const Real worst = sense == ObjectiveSense::Minimize ? kInfinity : -kInfinity;
        SCOPED_TRACE(worst);
        Equilibrium fixed = column(continuous(1.0, 1.0), {below(0.5)});
        fixed.sense = sense;
        const Result propagated = solve(fixed);
        EXPECT_TRUE(messages.contains(kRowProof));
        EXPECT_EQ(propagated.bound, worst);
        const Result presolved = solve_without(model_of(fixed));
        EXPECT_TRUE(messages.contains(kPresolveProof));
        EXPECT_EQ(presolved.bound, worst);
        Equilibrium fractional = column(integer(0.3, 0.6), {});
        fractional.sense = sense;
        EXPECT_EQ(solve(fractional).bound, worst);
        const Result searched = solve_without(model_of(fractional));
        EXPECT_EQ(searched.termination, TerminationStatus::Infeasible);
        EXPECT_EQ(searched.bound, worst);
    }
}

TEST_F(PropagateTest, Integer)
{
    const Result result = solve(root_of_two());
    expect_refuted(result);
    EXPECT_EQ(result.nodes, 0);
    EXPECT_FALSE(spans.contains(kPresolve));
}

TEST_F(PropagateTest, Crossed)
{
    expect_refuted(solve(crossed(1.0)));
    EXPECT_TRUE(messages.contains(kColumnProof));
    expect_kept(model_of(crossed(allowance(1.0) / 2.0)));
}

TEST_F(PropagateTest, Edge)
{
    const Real unit = allowance(1.0);
    const Row kept = below(1.0 - kKept * unit);
    expect_kept(model_of(column(continuous(1.0, 2.0), {kept})));
    const Row proved = below(1.0 - kProved * unit);
    expect_refuted(solve(column(continuous(1.0, 2.0), {proved})));
    EXPECT_TRUE(messages.contains(kRowProof));
}

TEST_F(PropagateTest, Rounded)
{
    env.options().set_double(Option::FeasAbs, 1e-6);
    const Row shifted{
        .function = {.constant = 60.0, .linear = {{.variable = 0, .coefficient = 1.0}}},
        .lower = -kInfinity,
        .upper = 60.0};
    expect_kept(model_of(column(continuous(1.9999999987376214e-06, kInfinity), {shifted})));
}

TEST_F(PropagateTest, Kept)
{
    const std::vector<Model> models = solvable();
    for (std::size_t k = 0; k < models.size(); ++k)
    {
        SCOPED_TRACE(k);
        expect_kept(models[k]);
    }
}

TEST_F(PropagateTest, Constant)
{
    const Row one_below_zero{.function = {.constant = 1.0}, .lower = -kInfinity, .upper = 0.0};
    const Result result = solve({.objective = {.constant = 4.0}, .rows = {one_below_zero}});
    expect_refuted(result);
    EXPECT_TRUE(messages.contains(kRowProof));
    EXPECT_EQ(result.objective, 4.0);
    EXPECT_TRUE(result.point.x.empty());
}

TEST_F(PropagateTest, Undefined)
{
    expect_refuted(solve(undefined_row(3.0)));
    expect_kept(undefined_row(kInfinity));
}

TEST_F(PropagateTest, Complement)
{
    const Result refuted = solve(matched(0.0, {above(1.5), below(0.5)}));
    expect_refuted(refuted);
    EXPECT_EQ(refuted.point.x.size(), 2U);
    EXPECT_EQ(refuted.point.rows.size(), 2U);
    EXPECT_EQ(refuted.point.bounds.size(), 2U);
    expect_kept(model_of(matched(1.0, {})));
}

TEST_F(PropagateTest, Callback)
{
    expect_kept(relayed({}));
    expect_refuted(solve(relayed({above(2.0)})));
    EXPECT_TRUE(messages.contains(kRowProof));
}

TEST_F(PropagateTest, Interrupted)
{
    const auto stop = [this](const Event &event)
    {
        if (event.module + "/" + event.text == kPropagation)
        {
            env.interrupt().request();
        }
    };
    env.events().add_hook(EventKind::Span, EventLevel::Info, stop);
    const Result result = solve(disc(2.0));
    EXPECT_EQ(result.termination, TerminationStatus::UserStop);
    EXPECT_EQ(result.claim, Claim::None);
    EXPECT_FALSE(messages.contains(kRowProof));
}
