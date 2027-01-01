#include "adapted.hpp"
#include "cones/kinds.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "derivatives.hpp"
#include "equilibrium.hpp"
#include "expr/forms/terms.hpp"
#include "far.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "random.hpp"
#include "refusal.hpp"
#include "solver/nlp/build/problem.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numeric>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::all_finite;
using biyos::ConeKind;
using biyos::Constraint;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Evaluation;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_offset;
using biyos::to_size;
using biyos::Variable;
using biyos::ipm::Bounds;
using biyos::ipm::Carrier;
using biyos::ipm::Conic;
using biyos::ipm::Form;
using biyos::ipm::Member;
using biyos::solver::nlp::multiplier_starts_of;
using biyos::solver::nlp::Problem;
using biyos::solver::nlp::starts_of;
using biyos::test::adapted;
using biyos::test::add_function;
using biyos::test::add_objective;
using biyos::test::add_outputs;
using biyos::test::add_power;
using biyos::test::conic;
using biyos::test::continuous;
using biyos::test::Engine;
using biyos::test::Equilibrium;
using biyos::test::expect_derivatives;
using biyos::test::expect_hessian;
using biyos::test::failure;
using biyos::test::gradient_of;
using biyos::test::infeasible;
using biyos::test::kEdge;
using biyos::test::model_of;
using biyos::test::overflowing;
using biyos::test::pick;
using biyos::test::Polynomial;
using biyos::test::quadratic;
using biyos::test::rows_of;
using biyos::test::unit;
using biyos::test::variable;

using Reals = std::vector<Real>;

const Reals kPoint{0.7, 1.3, 1.0, -0.4};
constexpr unsigned kSeed = 17;
constexpr int kDraws = 8;
constexpr int kSamples = 200;
constexpr Real kExact = 1e-12;

using Indices = std::vector<Index>;

struct Degenerate
{
    ConeKind kind;
    Indices functions;
    Reals parameters;
    Reals lower;
    Reals upper;
    Index rows;
};

const std::array kDegenerates{
    Degenerate{.kind = ConeKind::Nonnegative,
               .functions = {0, 1, 2},
               .parameters = {},
               .lower = {1.0, -kEdge},
               .upper = {kEdge, 2.0},
               .rows = 1},
    Degenerate{.kind = ConeKind::SecondOrder,
               .functions = {0},
               .parameters = {},
               .lower = {1.0, -kEdge},
               .upper = {kEdge, kEdge},
               .rows = 0},
    Degenerate{.kind = ConeKind::Rotated,
               .functions = {0, 1},
               .parameters = {},
               .lower = {1.0, -kEdge},
               .upper = {kEdge, 2.0},
               .rows = 0},
    Degenerate{.kind = ConeKind::Power,
               .functions = {1, 0},
               .parameters = {0.5, 0.5},
               .lower = {1.0, -kEdge},
               .upper = {kEdge, 2.0},
               .rows = 0},
    Degenerate{.kind = ConeKind::DualPower,
               .functions = {0},
               .parameters = {1.0},
               .lower = {1.0, -kEdge},
               .upper = {kEdge, kEdge},
               .rows = 0},
    Degenerate{.kind = ConeKind::Semidefinite,
               .functions = {2},
               .parameters = {},
               .lower = {-kEdge, -kEdge},
               .upper = {kEdge, kEdge},
               .rows = 1},
};

void add_cone(Model &model,
              ConeKind kind,
              std::span<const Index> functions,
              std::span<const Real> parameters = {})
{
    const std::array<Offset, 2> starts{0, to_offset(functions.size())};
    const std::array<Offset, 2> parameter_starts{0, to_offset(parameters.size())};
    model.add_cones(std::array{kind}, starts, functions, parameter_starts, parameters);
}

Model degenerate(const Degenerate &cone)
{
    Model model;
    model.add_variables(std::array{continuous(-kEdge, kEdge), continuous(-kEdge, kEdge)});
    model.add_functions(std::array{-1.0, 2.0, 0.0},
                        std::array<Offset, 4>{0, 1, 2, 4},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    add_cone(model, cone.kind, cone.functions, cone.parameters);
    return model;
}

Model pinned_member()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kEdge)});
    model.add_functions(
        std::array{0.0, 0.0, 1.0},
        std::array<Offset, 4>{0, 1, 2, 2},
        {{.variable = 0, .coefficient = -1.0}, {.variable = 0, .coefficient = 1.0}});
    add_cone(model, ConeKind::Nonnegative, Indices{0});
    add_cone(model, ConeKind::SecondOrder, Indices{1, 2});
    return model;
}

Polynomial scaled(Index index, Real coefficient, Real constant)
{
    return {.constant = constant, .linear = {{.variable = index, .coefficient = coefficient}}};
}

Model coned(const std::vector<Variable> &variables,
            ConeKind kind,
            const std::vector<Polynomial> &members)
{
    Model model;
    model.add_variables(variables);
    Indices functions;
    for (const Polynomial &member : members)
    {
        functions.push_back(add_function(model, member));
    }
    add_cone(model, kind, functions);
    return model;
}

Model lifted()
{
    Model model = model_of(Equilibrium{
        .variables = {continuous(-kEdge, kEdge), continuous(-kEdge, kEdge)},
        .rows = {{.function = variable(0), .lower = -1.0, .upper = 1.0}},
        .relations = {{.function = scaled(0, 2.0, 1.0), .multiplier = scaled(1, 3.0, 1.0)}}});
    const Index sum = add_function(
        model,
        {.constant = -1.0,
         .linear = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 2.0}}});
    const Index constant = add_function(model, {.constant = 9.0});
    add_cone(model, ConeKind::SecondOrder, Indices{constant, sum});
    return model;
}

void expect_member(const Member &member, Carrier carrier, Index index, Real sign, Real offset)
{
    EXPECT_EQ(member.carrier, carrier);
    EXPECT_EQ(member.index, index);
    EXPECT_EQ(member.sign, sign);
    EXPECT_EQ(member.offset, offset);
}

void expect_row(const Member &member, Index index)
{
    expect_member(member, Carrier::Row, index, 1.0, 0.0);
}

void expect_bounds(const Bounds &bounds, const Reals &lower, const Reals &upper)
{
    EXPECT_EQ(Reals(bounds.lower.begin(), bounds.lower.end()), lower);
    EXPECT_EQ(Reals(bounds.upper.begin(), bounds.upper.end()), upper);
}

Reals conic_values(const Reals &x)
{
    return {x[0] + x[3], 3.0 - 2.0 * x[2], x[1], x[0], 4.0, 3.0 * x[0] - 1.0};
}

Real member_value(const Member &member, const Reals &x, const Reals &rows)
{
    const Reals &values = member.carrier == Carrier::Variable ? x : rows;
    return member.sign * (values[to_size(member.index)] - member.offset);
}

Reals drawn(std::mt19937 &generator)
{
    std::uniform_real_distribution<Real> uniform(0.0, 1.0);
    return {uniform(generator), 2.0, uniform(generator), uniform(generator)};
}

Model shared()
{
    Model model = biyos::test::exponential();
    model.add_constraints(std::array{
        biyos::Constraint{.function = 0, .lower = -kInfinity, .upper = 10.0},
        biyos::Constraint{.function = 1, .lower = -1.0, .upper = 1.0},
    });
    return model;
}

Model bilinear()
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 0, .column = 1, .coefficient = 1.0}, {.row = 1, .column = 2, .coefficient = 2.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

struct Stated
{
    ConeKind kind;
    bool (*contains)(std::span<const Real> values);
};

Real norm(std::span<const Real> values)
{
    return std::sqrt(std::inner_product(values.begin(), values.end(), values.begin(), 0.0));
}

bool nonnegative(std::span<const Real> values)
{
    return std::ranges::all_of(values, [](Real value) { return value >= 0.0; });
}

bool second_order(std::span<const Real> values)
{
    return values[0] >= norm(values.subspan(1));
}

bool rotated(std::span<const Real> values)
{
    const Real tail = norm(values.subspan(2));
    return nonnegative(values.first(2)) && 2.0 * values[0] * values[1] >= tail * tail;
}

const std::array kStated{
    Stated{.kind = ConeKind::Nonnegative, .contains = nonnegative},
    Stated{.kind = ConeKind::SecondOrder, .contains = second_order},
    Stated{.kind = ConeKind::Rotated, .contains = rotated},
};

const std::vector<Variable> kOpen{continuous(-1.0, kInfinity),
                                  continuous(-kInfinity, kInfinity),
                                  continuous(-kInfinity, 1.5)};

Real between(Engine &engine, Real lower, Real upper)
{
    return lower + (upper - lower) * unit(engine);
}

Reals scattered(Engine &engine)
{
    Reals x(kOpen.size());
    std::ranges::generate(x, [&engine] { return between(engine, -2.0, 2.0); });
    return x;
}

std::vector<Polynomial> mixed(Engine &engine)
{
    const Real sign = pick(engine, 2) == 0 ? 1.0 : -1.0;
    const Real slope = sign * between(engine, 0.5, 2.0);
    const Real shift = between(engine, -1.0, 1.0);
    const Real constant = between(engine, 0.0, 2.0);
    const Real weight = between(engine, -1.0, 1.0);
    const Real curvature = between(engine, 0.5, 1.0);
    std::vector<Polynomial> members{
        variable(0),
        scaled(1, slope, shift),
        {.constant = constant},
        {.constant = 0.5,
         .linear = {{.variable = 0, .coefficient = 1.0}, {.variable = 2, .coefficient = weight}}},
        {.constant = 0.0,
         .linear = {{.variable = 1, .coefficient = 0.5}},
         .quadratic = {{.row = 2, .column = 2, .coefficient = curvature}}},
    };
    for (std::size_t k = members.size(); k > 1; --k)
    {
        std::swap(members[k - 1], members[pick(engine, k)]);
    }
    return members;
}

Real value_at(const Polynomial &polynomial, const Reals &x)
{
    Real value = polynomial.constant;
    for (const LinearTerm &term : polynomial.linear)
    {
        value += term.coefficient * x[to_size(term.variable)];
    }
    for (const QuadraticTerm &term : polynomial.quadratic)
    {
        value += term.coefficient * x[to_size(term.row)] * x[to_size(term.column)];
    }
    return value;
}

bool stated_at(const Stated &cone, const std::vector<Polynomial> &members, const Reals &x)
{
    Reals values;
    for (const Polynomial &member : members)
    {
        values.push_back(value_at(member, x));
    }
    return x[0] >= kOpen[0].lower && x[2] <= kOpen[2].upper && cone.contains(values);
}

bool inside(const Reals &values, const Bounds &bounds)
{
    for (std::size_t j = 0; j < values.size(); ++j)
    {
        if (values[j] < bounds.lower[j] || values[j] > bounds.upper[j])
        {
            return false;
        }
    }
    return true;
}

bool lowered_at(const Stated &cone, Problem &problem, const Reals &x)
{
    const Reals rows = rows_of(problem, x);
    bool held = inside(x, problem.variable_bounds()) && inside(rows, problem.row_bounds());
    for (const Conic &conic : problem.cones())
    {
        Reals values;
        for (const Member &member : conic.members)
        {
            values.push_back(member_value(member, x, rows));
        }
        held = held && cone.contains(values);
    }
    return held;
}

class ProblemTest : public ::testing::Test
{
  protected:
    Problem adapt(const Model &model)
    {
        evaluation_ = std::make_unique<Evaluation>(model, env.stream(), env.pool());
        return adapted(model, *evaluation_, lookup);
    }

    Env env;
    Lookup lookup{env.options()};

  private:
    std::unique_ptr<Evaluation> evaluation_;
};

TEST_F(ProblemTest, Shape)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    EXPECT_EQ(problem.shape().variables, 4);
    EXPECT_EQ(problem.shape().rows, 2);
    const Bounds variables = problem.variable_bounds();
    EXPECT_EQ(Reals(variables.lower.begin(), variables.lower.end()),
              (Reals{-kInfinity, 0.0, 1.0, -5.0}));
    EXPECT_EQ(Reals(variables.upper.begin(), variables.upper.end()),
              (Reals{kInfinity, 5.0, 1.0, 5.0}));
    const Bounds rows = problem.row_bounds();
    EXPECT_EQ(Reals(rows.lower.begin(), rows.lower.end()), (Reals{2.0, 1.0}));
    EXPECT_EQ(Reals(rows.upper.begin(), rows.upper.end()), (Reals{2.0, kInfinity}));
    EXPECT_EQ(variables.own.size(), 4U);
    EXPECT_EQ(rows.own.size(), 2U);
    const biyos::solver::nlp::Functions functions = problem.functions();
    EXPECT_EQ(functions.objective, model.objective(0).function);
    ASSERT_EQ(functions.rows.size(), 2U);
    EXPECT_EQ(functions.rows[0], model.constraint(0).function);
    EXPECT_EQ(functions.rows[1], model.constraint(1).function);
}

TEST_F(ProblemTest, OwnTolerance)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{1},
                         std::array{1e-4},
                         std::array{1e-5});
    Problem problem = adapt(model);
    const biyos::Band own = problem.row_bounds().own[1];
    EXPECT_EQ(own.absolute, 1e-4);
    EXPECT_EQ(own.relative, 1e-5);
}

TEST_F(ProblemTest, Starts)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.set_starts(Family::Variable, std::array<Index, 2>{3, 0}, std::array{-2.0, 0.5});
    model.set_multiplier_starts(Family::Constraint, std::array<Index, 1>{1}, std::array{1.5});
    EXPECT_EQ(starts_of(model, Family::Variable), (Reals{0.5, 0.0, 0.0, -2.0}));
    EXPECT_EQ(multiplier_starts_of(model, Family::Constraint), (Reals{0.0, 1.5}));
    model.set_multiplier_starts(Family::Variable, std::array<Index, 1>{2}, std::array{-0.5});
    Problem problem = adapt(model);
    const std::span<const Real> rows = problem.multiplier_starts().rows;
    EXPECT_EQ(Reals(rows.begin(), rows.end()), (Reals{0.0, 1.5}));
    const std::span<const Real> bounds = problem.multiplier_starts().variables;
    EXPECT_EQ(Reals(bounds.begin(), bounds.end()), (Reals{0.0, 0.0, -0.5, 0.0}));
}

TEST_F(ProblemTest, Patterns)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const biyos::linalg::Columns &jacobian = problem.jacobian_pattern();
    EXPECT_EQ(jacobian.height(), 2);
    EXPECT_EQ(std::vector<Offset>(jacobian.starts().begin(), jacobian.starts().end()),
              (std::vector<Offset>{0, 2, 2, 2, 4}));
    EXPECT_EQ(std::vector<Index>(jacobian.rows().begin(), jacobian.rows().end()),
              (std::vector<Index>{0, 1, 0, 1}));
    const biyos::linalg::Pattern &hessian = problem.hessian_pattern();
    EXPECT_EQ(std::vector<Offset>(hessian.starts().begin(), hessian.starts().end()),
              (std::vector<Offset>{0, 2, 3, 4, 5}));
    EXPECT_EQ(std::vector<Index>(hessian.rows().begin(), hessian.rows().end()),
              (std::vector<Index>{0, 2, 1, 2, 3}));
}

TEST_F(ProblemTest, Linear)
{
    const Model curved = quadratic(ObjectiveSense::Minimize);
    EXPECT_FALSE(adapt(curved).linear());
    const Model flat = infeasible();
    EXPECT_TRUE(adapt(flat).linear());
}

TEST_F(ProblemTest, Affine)
{
    Model model = bilinear();
    EXPECT_TRUE(adapt(model).affine());
    model.add_constraints(std::array{Constraint{.function = 0, .lower = 0.0, .upper = 1.0}});
    EXPECT_FALSE(adapt(model).affine());
    EXPECT_FALSE(adapt(shared()).affine());
}

TEST_F(ProblemTest, Bilinear)
{
    const Model model = bilinear();
    Problem problem = adapt(model);
    const biyos::linalg::Pattern &hessian = problem.hessian_pattern();
    EXPECT_EQ(std::vector<Offset>(hessian.starts().begin(), hessian.starts().end()),
              (std::vector<Offset>{0, 2, 4, 5}));
    EXPECT_EQ(std::vector<Index>(hessian.rows().begin(), hessian.rows().end()),
              (std::vector<Index>{0, 1, 1, 2, 2}));
    expect_hessian(problem, {0.7, 1.3, -0.4}, 0.5, {});
}

TEST_F(ProblemTest, Values)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    const Reals x{1.5, 0.0, 1.0, 0.5};
    Reals rows(2);
    EXPECT_NEAR(problem.trial(x, rows), 5.0, 1e-12);
    EXPECT_EQ(rows, (Reals{2.0, 1.0}));
    EXPECT_NEAR(problem.objective(x), 5.0, 1e-12);
    EXPECT_EQ(rows_of(problem, x), (Reals{2.0, 1.0}));
    EXPECT_EQ(gradient_of(problem, x), (Reals{0.0, 2.0, 1.5, -3.0}));
}

TEST_F(ProblemTest, Maximize)
{
    const Model least = quadratic(ObjectiveSense::Minimize);
    const Model most = quadratic(ObjectiveSense::Maximize);
    Problem minimized = adapt(least);
    const Real objective = minimized.objective(kPoint);
    const Reals gradient = gradient_of(minimized, kPoint);
    Problem maximized = adapt(most);
    EXPECT_EQ(minimized.sense(), 1.0);
    EXPECT_EQ(maximized.sense(), -1.0);
    EXPECT_NEAR(maximized.objective(kPoint), objective, 1e-12);
    const Reals found = gradient_of(maximized, kPoint);
    for (std::size_t j = 0; j < found.size(); ++j)
    {
        EXPECT_NEAR(found[j], gradient[j], 1e-12) << "variable " << j;
    }
    expect_derivatives(maximized, kPoint, {0.3, -0.8});
}

TEST_F(ProblemTest, NoObjective)
{
    Model model = quadratic(ObjectiveSense::Minimize);
    model.delete_objectives(std::array<Index, 1>{0});
    Problem problem = adapt(model);
    EXPECT_EQ(problem.objective(kPoint), 0.0);
    EXPECT_FALSE(problem.functions().objective);
    EXPECT_EQ(gradient_of(problem, kPoint), Reals(4, 0.0));
    expect_hessian(problem, kPoint, 1.0, {0.3, -0.8});
}

TEST_F(ProblemTest, Quadratic)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    expect_derivatives(problem, kPoint, {0.3, -0.8});
}

TEST_F(ProblemTest, Exponential)
{
    const Model model = biyos::test::exponential();
    Problem problem = adapt(model);
    expect_derivatives(problem, {0.9, -0.3}, {0.4, 1.7});
}

TEST_F(ProblemTest, Trial)
{
    Index evaluations = 0;
    const Model model = overflowing(&evaluations);
    Problem problem = adapt(model);
    const Reals x{0.0};
    EXPECT_EQ(problem.trial(x, {}), 1.0);
    const Index evaluated = evaluations;
    EXPECT_EQ(problem.objective(x), 1.0);
    EXPECT_EQ(evaluations, evaluated);
}

TEST_F(ProblemTest, NonfiniteTrial)
{
    const Model model = overflowing();
    Problem problem = adapt(model);
    const Reals x{2.0 * kEdge};
    EXPECT_EQ(problem.trial(x, {}), kInfinity);
    EXPECT_EQ(failure([&] { problem.objective(x); }, ErrorKind::Callback),
              "callback: callback 0: check 'finite output' failed: function output 0 is inf");
}

TEST_F(ProblemTest, Smooth)
{
    const Reals origin{0.0};
    const Reals beside{0.5};
    for (const auto &[exponent, smooth] :
         {std::pair(2.0, true), {1.5, false}, {0.5, false}, {-1.0, false}})
    {
        SCOPED_TRACE(exponent);
        Model model;
        model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
        add_objective(model, add_function(model, {}), ObjectiveSense::Minimize);
        add_power(model, 0, exponent);
        Evaluation evaluation(model, env.stream(), env.pool());
        Problem problem = adapted(model, evaluation, lookup);
        EXPECT_TRUE(problem.smooth(beside));
        EXPECT_EQ(problem.smooth(origin), smooth);
    }
}

TEST_F(ProblemTest, SmoothOutputs)
{
    for (const auto &outputs : {std::array{1.0, 2.0, 3.0},
                                {kInfinity, 2.0, 3.0},
                                {1.0, kInfinity, 3.0},
                                {1.0, 2.0, kInfinity}})
    {
        Model model;
        model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
        add_objective(model, add_function(model, {}), ObjectiveSense::Minimize);
        add_outputs(model, 0, outputs);
        Evaluation evaluation(model, env.stream(), env.pool());
        Problem problem = adapted(model, evaluation, lookup);
        EXPECT_EQ(problem.smooth(Reals{0.0}), all_finite(outputs));
    }
}

TEST_F(ProblemTest, SmoothKept)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    add_objective(model, add_function(model, {}), ObjectiveSense::Minimize);
    add_power(model, 0, 2.0);
    Evaluation evaluation(model, env.stream(), env.pool());
    Problem problem = adapted(model, evaluation, lookup);
    const Reals beside{0.5};
    const Real value = problem.objective(beside);
    const Reals slopes = gradient_of(problem, beside);
    EXPECT_TRUE(problem.smooth(Reals{3.0}));
    EXPECT_EQ(problem.objective(beside), value);
    EXPECT_EQ(gradient_of(problem, beside), slopes);
}

TEST_F(ProblemTest, RoughValues)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    add_objective(model, add_function(model, {}), ObjectiveSense::Minimize);
    add_power(model, 0, -1.0);
    Evaluation evaluation(model, env.stream(), env.pool());
    Problem problem = adapted(model, evaluation, lookup);
    const Reals origin{0.0};
    EXPECT_FALSE(problem.smooth(origin));
    EXPECT_NE(failure([&] { problem.objective(origin); }, ErrorKind::Callback), "");
}

TEST_F(ProblemTest, SharedFunctions)
{
    const Model model = shared();
    Problem problem = adapt(model);
    EXPECT_EQ(problem.shape().rows, 4);
    expect_derivatives(problem, {0.9, -0.3}, {0.4, 1.7, -0.6, 2.1});
}

TEST_F(ProblemTest, Cones)
{
    const Model model = conic();
    Problem problem = adapt(model);
    const auto cones = problem.cones();
    ASSERT_EQ(cones.size(), 3U);
    ASSERT_EQ(cones[0].members.size(), 3U);
    expect_member(cones[0].members[0], Carrier::Variable, 0, 1.0, 0.0);
    expect_member(cones[0].members[1], Carrier::Variable, 2, -2.0, 1.5);
    expect_row(cones[0].members[2], 2);
    ASSERT_EQ(cones[1].members.size(), 3U);
    expect_member(cones[1].members[0], Carrier::Variable, 0, 3.0, 1.0 / 3.0);
    expect_row(cones[1].members[1], 3);
    expect_row(cones[1].members[2], 4);
    ASSERT_EQ(cones[2].members.size(), 2U);
    expect_row(cones[2].members[0], 5);
    expect_row(cones[2].members[1], 6);
}

TEST_F(ProblemTest, ConeRows)
{
    const Model model = conic();
    Problem problem = adapt(model);
    EXPECT_EQ(problem.shape().variables, 4);
    EXPECT_EQ(problem.shape().rows, 7);
    const auto rows = problem.functions().rows;
    EXPECT_EQ(Indices(rows.begin(), rows.end()), (Indices{0, 0, 0, 2, 4, 2, 4}));
    const Real free = -kInfinity;
    expect_bounds(problem.row_bounds(),
                  {-1.0, 0.0, free, free, free, free, free},
                  {1.0, kInfinity, kInfinity, kInfinity, kInfinity, kInfinity, kInfinity});
    EXPECT_EQ(problem.multiplier_starts().rows.size(), 7U);
}

TEST_F(ProblemTest, ConeBounds)
{
    const Model model = conic();
    Problem problem = adapt(model);
    const Bounds bounds = problem.variable_bounds();
    expect_bounds(bounds, {0.0, 2.0, 0.0, -kInfinity}, {kInfinity, 2.0, 1.5, kInfinity});
    EXPECT_FALSE(std::signbit(bounds.lower[0]));
}

TEST_F(ProblemTest, ConeBand)
{
    Model model = conic();
    model.set_tolerances(Family::Cone,
                         std::array<Index, 2>{0, 2},
                         std::array{1e-4, 1e-3},
                         std::array{1e-5, 1e-6});
    Problem problem = adapt(model);
    const auto own = problem.row_bounds().own;
    EXPECT_EQ(own[1].absolute, 1e-3);
    EXPECT_EQ(own[1].relative, 1e-6);
    EXPECT_EQ(own[2].absolute, 1e-4);
    EXPECT_EQ(own[2].relative, 1e-5);
    EXPECT_TRUE(std::isnan(own[3].absolute));
}

TEST_F(ProblemTest, ConeValues)
{
    const Model model = conic();
    Problem problem = adapt(model);
    const std::array<Indices, 3> functions{Indices{3, 1, 0}, Indices{5, 2, 4}, Indices{2, 4}};
    std::mt19937 generator(kSeed);
    Reals rows(7);
    for (int draw = 0; draw < kDraws; ++draw)
    {
        const Reals x = drawn(generator);
        problem.rows(x, rows);
        const Reals values = conic_values(x);
        for (std::size_t k = 0; k < functions.size(); ++k)
        {
            for (std::size_t m = 0; m < functions[k].size(); ++m)
            {
                const Real expected = values[to_size(functions[k][m])];
                const Real actual = member_value(problem.cones()[k].members[m], x, rows);
                EXPECT_NEAR(actual, expected, kExact) << "cone " << k << " member " << m;
            }
        }
    }
}

TEST_F(ProblemTest, ConeSlices)
{
    const Model model = conic();
    Problem problem = adapt(model);
    TimingTree tree;
    const Form form = Form::build(problem, lookup, Timing{env.stream(), tree});
    const auto slices = form.slices();
    ASSERT_EQ(slices.size(), 3U);
    EXPECT_EQ(slices[0].selection.columns, (Indices{0, 1, 5}));
    EXPECT_EQ(slices[1].selection.columns, (Indices{0, 6, 7}));
    EXPECT_EQ(slices[2].selection.columns, (Indices{8, 9}));
    EXPECT_EQ(slices[1].selection.offsets, (Reals{1.0 / 3.0, 0.0, 0.0}));
}

TEST_F(ProblemTest, Degenerate)
{
    for (const Degenerate &cone : kDegenerates)
    {
        const Model model = degenerate(cone);
        Problem problem = adapt(model);
        EXPECT_TRUE(problem.cones().empty());
        expect_bounds(problem.variable_bounds(), cone.lower, cone.upper);
        ASSERT_EQ(problem.shape().rows, cone.rows);
        if (cone.rows > 0)
        {
            EXPECT_EQ(problem.row_bounds().lower[0], 0.0);
            EXPECT_EQ(problem.row_bounds().upper[0], kInfinity);
            EXPECT_EQ(problem.functions().rows[0], 2);
        }
    }
}

TEST_F(ProblemTest, PinnedMember)
{
    const Model model = pinned_member();
    Problem problem = adapt(model);
    EXPECT_EQ(problem.variable_bounds().upper[0], 0.0);
    ASSERT_EQ(problem.cones().size(), 1U);
    expect_row(problem.cones()[0].members[0], 0);
    expect_row(problem.cones()[0].members[1], 1);
}

TEST_F(ProblemTest, ZeroCoefficient)
{
    const Polynomial padded{
        .constant = -2.0,
        .linear = {{.variable = 0, .coefficient = 0.0}, {.variable = 1, .coefficient = 2.0}}};
    const Model model = coned({continuous(-5.0, 5.0), continuous(-5.0, 5.0)},
                              ConeKind::Nonnegative,
                              {scaled(0, 0.0, 0.0), padded});
    Problem problem = adapt(model);
    expect_bounds(problem.variable_bounds(), {-5.0, 1.0}, {5.0, 5.0});
    expect_bounds(problem.row_bounds(), {0.0}, {kInfinity});
}

TEST_F(ProblemTest, TighterBound)
{
    const Model model = coned(
        {continuous(2.0, kInfinity), continuous(-kInfinity, 3.0), continuous(-5.0, 5.0)},
        ConeKind::Nonnegative,
        {scaled(0, 1.0, -1.0), scaled(1, -1.0, 4.0), scaled(2, 1.0, -3.0), scaled(2, 1.0, -1.0)});
    Problem problem = adapt(model);
    expect_bounds(problem.variable_bounds(), {2.0, -kInfinity, 3.0}, {kInfinity, 3.0, 5.0});
    EXPECT_EQ(problem.shape().rows, 0);
}

TEST_F(ProblemTest, QuadraticMember)
{
    Polynomial curve = variable(0);
    curve.quadratic = {{.row = 0, .column = 0, .coefficient = 1.0}};
    Model model = coned({continuous(-5.0, 5.0), continuous(-5.0, 5.0)},
                        ConeKind::SecondOrder,
                        {variable(1), curve});
    add_cone(model, ConeKind::Nonnegative, Indices{1});
    Problem problem = adapt(model);
    expect_bounds(problem.variable_bounds(), {-5.0, -5.0}, {5.0, 5.0});
    expect_bounds(problem.row_bounds(), {0.0, -kInfinity}, {kInfinity, kInfinity});
    ASSERT_EQ(problem.cones().size(), 1U);
    expect_member(problem.cones()[0].members[0], Carrier::Variable, 1, 1.0, 0.0);
    expect_row(problem.cones()[0].members[1], 1);
}

TEST_F(ProblemTest, DistantRoot)
{
    const Model model = coned({continuous(-kInfinity, kInfinity), continuous(-5.0, 5.0)},
                              ConeKind::SecondOrder,
                              {variable(1), scaled(0, 1e-300, 1e300), scaled(0, 1e-300, -1e300)});
    Problem problem = adapt(model);
    ASSERT_EQ(problem.cones().size(), 1U);
    expect_row(problem.cones()[0].members[1], 0);
    expect_row(problem.cones()[0].members[2], 1);
    TimingTree tree;
    EXPECT_NO_THROW(Form::build(problem, lookup, Timing{env.stream(), tree}));
}

TEST_F(ProblemTest, LiftedRows)
{
    const Model model = lifted();
    Problem problem = adapt(model);
    const auto rows = problem.functions().rows;
    EXPECT_EQ(Indices(rows.begin(), rows.end()), (Indices{1, 2, 3, 5, 4}));
    ASSERT_EQ(problem.cones().size(), 1U);
    expect_row(problem.cones()[0].members[0], 3);
    expect_row(problem.cones()[0].members[1], 4);
    const Reals values = rows_of(problem, {1.0, 2.0, 0.0, 0.0});
    EXPECT_EQ(values, (Reals{1.0, 3.0, 7.0, 9.0, 4.0}));
}

TEST_F(ProblemTest, LoweredSet)
{
    Engine engine(kSeed);
    for (const Stated &cone : kStated)
    {
        int held = 0;
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const std::vector<Polynomial> members = mixed(engine);
            const Model model = coned(kOpen, cone.kind, members);
            Problem problem = adapt(model);
            for (int point = 0; point < kSamples; ++point)
            {
                const Reals x = scattered(engine);
                const bool stated = stated_at(cone, members, x);
                EXPECT_EQ(lowered_at(cone, problem, x), stated)
                    << "draw " << draw << " point " << point;
                held += stated ? 1 : 0;
            }
        }
        EXPECT_GT(held, kDraws);
        EXPECT_LT(held, kDraws * kSamples / 2);
    }
}

TEST_F(ProblemTest, Coneless)
{
    const Model model = quadratic(ObjectiveSense::Minimize);
    Problem problem = adapt(model);
    EXPECT_TRUE(problem.cones().empty());
}

}
