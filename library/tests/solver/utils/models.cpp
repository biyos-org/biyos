#include "models.hpp"

#include "biyos/biyos.h"
#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Index kWeibullRows = 99;

Real exp_below(Real x, Real limit) noexcept
{
    return x > limit ? kInfinity : std::exp(x);
}

int exp_part(const Request &request, std::span<Real> out, void *data)
{
    if (data != nullptr)
    {
        ++*static_cast<Index *>(data);
    }
    out[0] = exp_below(request.x[0], kEdge);
    return 0;
}

int punctured_part(const Request &request, std::span<Real> out, void *data)
{
    const bool defined = !identical(request.x[0], 0.0);
    out[0] = defined ? request.x[0] : std::numeric_limits<Real>::quiet_NaN();
    return defined ? 0 : *static_cast<const int *>(data);
}

int unit_part(const Request &, std::span<Real> out, void *)
{
    out[0] = 1.0;
    return 0;
}

struct Planar
{
    Real upper;
    std::array<Real, 2> objective;
    std::array<Real, 2> row;
    Real lower;
};

Model planar(const Planar &shape)
{
    Model model;
    model.add_variables(
        std::array{continuous(0.0, shape.upper), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = shape.objective[0]},
                         {.variable = 1, .coefficient = shape.objective[1]},
                         {.variable = 0, .coefficient = shape.row[0]},
                         {.variable = 1, .coefficient = shape.row[1]}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = shape.lower, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model box()
{
    Model model;
    model.add_variables(std::array{continuous(-2.0, 2.0), continuous(-2.0, 2.0)});
    return model;
}

void add_squares(Model &model, Index function, Real coefficient)
{
    model.add_quadratic_terms(std::array{function},
                              std::array<Offset, 2>{0, 2},
                              {{.row = 0, .column = 0, .coefficient = coefficient},
                               {.row = 1, .column = 1, .coefficient = coefficient}});
}

Offset shifted(Model &model, Index variable, Real origin)
{
    const std::array node{model.add_variable_node(variable)};
    return model.add_node(BIYOS_OP_SUM, node, std::array{origin, 1.0});
}

}

Variable continuous(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Continuous, .lower = lower, .upper = upper};
}

void add_objective(Model &model, Index function, ObjectiveSense sense)
{
    Objective objective = default_objective(function, 0);
    objective.sense = sense;
    model.add_objectives(std::array{objective});
}

Model quadratic(ObjectiveSense sense)
{
    const Real sign = sense == ObjectiveSense::Minimize ? 1.0 : -1.0;
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(0.0, 5.0),
                                   continuous(1.0, 1.0),
                                   continuous(-5.0, 5.0)});
    model.add_functions(std::array{9.0 * sign, 0.0, 0.0},
                        std::array<Offset, 4>{0, 3, 5, 7},
                        {{.variable = 0, .coefficient = -4.0 * sign},
                         {.variable = 1, .coefficient = 2.0 * sign},
                         {.variable = 3, .coefficient = -4.0 * sign},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 3, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 3, .coefficient = -1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 4},
                              {{.row = 0, .column = 0, .coefficient = sign},
                               {.row = 1, .column = 1, .coefficient = sign},
                               {.row = 3, .column = 3, .coefficient = sign},
                               {.row = 0, .column = 2, .coefficient = sign}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 2.0, .upper = 2.0},
                                     Constraint{.function = 2, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, sense);
    return model;
}

Model exponential()
{
    Model model;
    model.add_variables(std::array{continuous(0.5, kInfinity), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 0, 2, 4},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -1.0}});
    const std::array first{model.add_variable_node(0)};
    const std::array second{model.add_variable_node(1)};
    const std::array terms{model.add_node(BIYOS_OP_EXP, first, {}),
                           model.add_node(BIYOS_OP_EXP, second, {})};
    const std::array sum{model.add_node(BIYOS_OP_SUM, terms, std::array{0.0, 1.0, 1.0})};
    model.attach_expressions(std::array<Index, 1>{0}, sum);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 0.0, .upper = 0.0},
                                     Constraint{.function = 2, .lower = -kInfinity, .upper = 3.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model tilted()
{
    Model model;
    model.add_variables(
        std::array{Variable{.kind = VariableKind::Integer, .lower = 0.0, .upper = 2.0},
                   continuous(0.0, 3.0)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = -1.0}});
    const std::array column{model.add_variable_node(1)};
    const std::array shifted{model.add_node(BIYOS_OP_SUM, column, std::array{-1.0, 1.0})};
    const std::array root{model.add_node(BIYOS_OP_CPOW, shifted, std::array{2.0})};
    model.attach_expressions(std::array<Index, 1>{0}, root);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model double_well()
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 0.5}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = -2.0}});
    const std::array x{model.add_variable_node(0)};
    const std::array power{model.add_node(BIYOS_OP_CPOW, x, std::array{4.0})};
    model.attach_expressions(std::array<Index, 1>{0}, power);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model upper_bound()
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = -2.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 0.5}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model infeasible()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 2.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model parallel(Real miss)
{
    constexpr Real kSide = 0.98;
    Model model;
    model.add_variables(std::array{continuous(-4.1, kInfinity), continuous(-1.7, kInfinity)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 2, 4, 6},
                        {{.variable = 0, .coefficient = 1.7},
                         {.variable = 1, .coefficient = 3.0},
                         {.variable = 0, .coefficient = -1.5},
                         {.variable = 1, .coefficient = -1.6},
                         {.variable = 0, .coefficient = -1.5},
                         {.variable = 1, .coefficient = -1.6}});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 0, .column = 0, .coefficient = 0.7}, {.row = 1, .column = 1, .coefficient = 2.0}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = kSide, .upper = kSide},
                   Constraint{.function = 2, .lower = kSide + miss, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model half_plane(Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity), continuous(0.0, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 3},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 2.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = upper}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model costly()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity), continuous(0.0, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = 1e4},
                         {.variable = 1, .coefficient = 2e4},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model spread(Index count)
{
    Model model;
    model.add_variables(std::vector<Variable>(to_size(count), continuous(0.0, kInfinity)));
    std::vector<LinearTerm> terms;
    for (Index variable = 0; variable < count; ++variable)
    {
        terms.push_back({.variable = variable, .coefficient = 1.0});
    }
    terms.push_back({.variable = 0, .coefficient = 1.0});
    model.add_functions(std::array{0.0, 0.0}, std::array<Offset, 3>{0, count, count + 1}, terms);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model dense(Index count)
{
    Model model;
    model.add_variables(std::vector<Variable>(to_size(count), continuous(-1.0, 1.0)));
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    std::vector<Offset> variables;
    for (Index variable = 0; variable < count; ++variable)
    {
        variables.push_back(model.add_variable_node(variable));
    }
    std::vector<Real> values(variables.size() + 1, 1.0);
    values[0] = -1.0;
    const std::array sum{model.add_node(BIYOS_OP_SUM, variables, values)};
    const std::array square{model.add_node(BIYOS_OP_CPOW, sum, std::array{2.0})};
    model.attach_expressions(std::array<Index, 1>{0}, square);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model tied(Real upper)
{
    return planar({.upper = upper, .objective = {-2.0, 1.0}, .row = {-1.0, 1.0}, .lower = 0.0});
}

Model joined(Real upper)
{
    return planar({.upper = upper, .objective = {-1e-9, 1.0}, .row = {1.0, 1.0}, .lower = 1.0});
}

Model simplex(std::span<const Real> costs)
{
    const Index count = to_index(costs.size());
    Model model;
    model.add_variables(std::vector<Variable>(costs.size(), continuous(0.0, kInfinity)));
    std::vector<LinearTerm> terms;
    for (Index variable = 0; variable < count; ++variable)
    {
        terms.push_back({.variable = variable, .coefficient = costs[to_size(variable)]});
    }
    for (Index variable = 0; variable < count; ++variable)
    {
        terms.push_back({.variable = variable, .coefficient = 1.0});
    }
    model.add_functions(std::array{0.0, 0.0}, std::array<Offset, 3>{0, count, 2 * count}, terms);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = 1.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model far_row(Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity), continuous(1.0, 1.0)});
    model.add_functions(std::array{1.0, 0.0},
                        std::array<Offset, 3>{0, 1, 3},
                        {{.variable = 0, .coefficient = -2.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = upper}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model heavy_row(Index fixed)
{
    Model model;
    std::vector<Variable> variables(to_size(fixed + 1), continuous(0.0, 0.0));
    variables[0] = continuous(0.0, 10.0);
    model.add_variables(variables);
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1e3}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model overflowing(Index *evaluations)
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = -2.0}});
    const std::array<Index, 1> functions{0};
    const std::array<Index, 1> variables{0};
    const Index callback = model.add_callback(functions, evaluations);
    model.set_callback_function(callback, exp_part);
    model.set_callback_jacobian(callback, functions, variables, exp_part);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model punctured(int *status)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = kSteep}});
    const std::array<Index, 1> functions{0};
    const std::array<Index, 1> variables{0};
    const Index callback = model.add_callback(functions, status);
    model.set_callback_function(callback, punctured_part);
    model.set_callback_jacobian(callback, functions, variables, unit_part);
    return model;
}

Model weibull()
{
    const std::array<Real, 3> origin{100.0, 12.5, 3.0};
    Model model;
    model.add_variables(std::array{continuous(0.1 - origin[0], 100.0 - origin[0]),
                                   continuous(-origin[1], 25.6 - origin[1]),
                                   continuous(-origin[2], 5.0 - origin[2])});
    std::vector<Real> constants{0.0};
    std::vector<Index> functions;
    std::vector<Offset> roots;
    const std::array scale{shifted(model, 0, origin[0])};
    const std::array shift{shifted(model, 1, origin[1])};
    const std::array shape{shifted(model, 2, origin[2])};
    for (Index i = 1; i <= kWeibullRows; ++i)
    {
        const Real level = 0.01 * static_cast<Real>(i);
        const Real point = 25.0 + std::pow(-50.0 * std::log(level), 2.0 / 3.0);
        constants.push_back(-level);
        functions.push_back(i);
        const std::array gap{model.add_node(BIYOS_OP_SUM, shift, std::array{point, -1.0})};
        const std::array power{model.add_node(BIYOS_OP_POW, std::array{gap[0], shape[0]}, {})};
        const std::array ratio{model.add_node(BIYOS_OP_DIV, std::array{power[0], scale[0]}, {})};
        const std::array negated{model.add_node(BIYOS_OP_NEG, ratio, {})};
        roots.push_back(model.add_node(BIYOS_OP_EXP, negated, {}));
    }
    model.add_functions(constants, std::vector<Offset>(constants.size() + 1, 0), {});
    model.attach_expressions(functions, roots);
    std::vector<Constraint> rows;
    for (const Index function : functions)
    {
        rows.push_back({.function = function, .lower = 0.0, .upper = 0.0});
    }
    model.add_constraints(rows);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model underflowing()
{
    Model model;
    model.add_variables(std::array{continuous(kUnderflow, 2.0 * kUnderflow)});
    model.add_functions(std::array{0.0, 1.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0)};
    const std::array negated{model.add_node(BIYOS_OP_NEG, x, {})};
    const std::array decay{model.add_node(BIYOS_OP_EXP, negated, {})};
    model.attach_expressions(std::array<Index, 1>{1}, decay);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 0.0, .upper = 0.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model receding()
{
    constexpr Index kRows = 10;
    constexpr Real kMiss = 1.15e-5;
    constexpr Real kFar = 100.0;
    const std::array<Index, 2> shares{kRows, kRows + 1};
    Model model;
    std::vector<Offset> starts{0};
    std::vector<Index> functions;
    std::vector<Offset> roots;
    std::vector<Constraint> rows;
    for (Index i = 0; i < kRows; ++i)
    {
        model.add_variables(std::array{continuous(0.01, kInfinity)});
        model.set_starts(Family::Variable, std::array{i}, std::array{kFar});
        const std::array x{model.add_variable_node(i)};
        const std::array ratio{model.add_node(BIYOS_OP_SUM, x, std::array{0.0, 1.0 / kFar})};
        roots.push_back(model.add_node(BIYOS_OP_CPOW, ratio, std::array{-2.0}));
        functions.push_back(i + 1);
        rows.push_back({.function = i + 1, .lower = -kInfinity, .upper = 0.0});
        starts.push_back(0);
    }
    model.add_variables(std::array{continuous(0.0, kInfinity), continuous(0.0, kInfinity)});
    model.set_starts(Family::Variable, shares, std::array{0.5, 0.5});
    starts.insert(starts.end(), {0, 2, 4});
    model.add_functions(std::vector<Real>(starts.size() - 1),
                        starts,
                        {{.variable = shares[0], .coefficient = 1.0},
                         {.variable = shares[1], .coefficient = 1.0},
                         {.variable = shares[0], .coefficient = 1.0},
                         {.variable = shares[1], .coefficient = 1.0}});
    model.attach_expressions(functions, roots);
    rows.push_back({.function = kRows + 1, .lower = -kInfinity, .upper = 1.0});
    rows.push_back({.function = kRows + 2, .lower = 1.0 + kMiss, .upper = kInfinity});
    model.add_constraints(rows);
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model paired(const Pairing &pairing)
{
    Model model;
    model.add_variables(
        std::array{continuous(-kInfinity, kInfinity), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0, pairing.centre * pairing.centre},
                        std::array<Offset, 4>{0, 1, 2, 4},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = -2.0 * pairing.centre},
                         {.variable = 1, .coefficient = pairing.slope}});
    model.add_quadratic_terms(std::array<Index, 1>{2},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    model.add_complements(std::array{
        Complement{.function = 0, .lower = pairing.lower, .upper = kInfinity, .multiplier = 1}});
    add_objective(model, 2, ObjectiveSense::Minimize);
    return model;
}

Model steep(Index objective)
{
    Model model;
    model.add_variables(std::array{continuous(kDistant, 2.0 * kDistant)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1e300}});
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -kInfinity, .upper = 1.0},
                                     Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    add_objective(model, objective, ObjectiveSense::Minimize);
    return model;
}

Model bowl(ObjectiveSense sense, Real diagonal)
{
    Model model = box();
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -0.5},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    add_squares(model, 0, diagonal);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    add_objective(model, 0, sense);
    return model;
}

Model bowl(ObjectiveSense sense, Real diagonal, Real cross)
{
    Model model = bowl(sense, diagonal);
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 1, .coefficient = cross}});
    return model;
}

Model ring(Real centre, Real lower, Real upper)
{
    Model model = box();
    model.add_functions(std::array{centre * centre, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = -2.0 * centre}});
    add_squares(model, 0, 1.0);
    add_squares(model, 1, 1.0);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = lower, .upper = upper}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model wave()
{
    Model model = box();
    model.add_functions(std::array{2.0, 0.0},
                        std::array<Offset, 3>{0, 2, 3},
                        {{.variable = 0, .coefficient = -2.0},
                         {.variable = 1, .coefficient = -2.0},
                         {.variable = 1, .coefficient = 1.0}});
    add_squares(model, 0, 1.0);
    const std::array x{model.add_variable_node(0)};
    const std::array sine{model.add_node(BIYOS_OP_SIN, x, {})};
    model.attach_expressions(std::array<Index, 1>{1}, sine);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 0.5}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model ramp(Real lower)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1e12), continuous(lower, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = -1e-9},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model logarithm(Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(1.0, upper)});
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    const std::array x{model.add_variable_node(0)};
    const std::array log{model.add_node(BIYOS_OP_LOG, x, {})};
    model.attach_expressions(std::array<Index, 1>{0}, log);
    add_objective(model, 0, ObjectiveSense::Maximize);
    return model;
}

Model shallow()
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = -1e-6}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1e-12}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model incline()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = -1e-9}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model curved()
{
    Model model;
    model.add_variables(std::array{continuous(-1e-5, 1e-5), continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 1, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.7e308}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 1e300}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model conic()
{
    Model model;
    model.add_variables(std::array{continuous(-kInfinity, kInfinity),
                                   continuous(2.0, 2.0),
                                   continuous(0.0, 10.0),
                                   continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 3.0, 0.0, 0.0, 4.0, -1.0},
                        std::array<Offset, 7>{0, 2, 3, 4, 5, 5, 6},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 3, .coefficient = 1.0},
                         {.variable = 2, .coefficient = -2.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 3.0}});
    model.add_constraints(std::array{Constraint{.function = 0, .lower = -1.0, .upper = 1.0}});
    const std::array kinds{ConeKind::SecondOrder,
                           ConeKind::SecondOrder,
                           ConeKind::Nonnegative,
                           ConeKind::SecondOrder,
                           ConeKind::SecondOrder};
    const std::array<Offset, 6> starts{0, 3, 6, 8, 9, 11};
    const std::array<Index, 11> functions{3, 1, 0, 5, 2, 4, 3, 0, 1, 2, 4};
    const std::array<Offset, 6> parameter_starts{0, 0, 0, 0, 0, 0};
    model.add_cones(kinds, starts, functions, parameter_starts, {});
    return model;
}

Model short_row(const Variable &first, Real miss)
{
    Model model;
    model.add_variables(std::array{first, continuous(0.0, 1.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -1e3},
                         {.variable = 0, .coefficient = 1e-3},
                         {.variable = 1, .coefficient = 1e-3}});
    model.add_constraints(
        std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 3e-3 - miss}});
    add_objective(model, 0, ObjectiveSense::Maximize);
    return model;
}

Model doubled(Model model)
{
    const Index function = model.n_functions();
    model.add_functions(
        std::array{0.0},
        std::array<Offset, 2>{0, 2},
        {{.variable = 0, .coefficient = 2e-3}, {.variable = 1, .coefficient = 2e-3}});
    model.add_constraints(
        std::array{Constraint{.function = function, .lower = -kInfinity, .upper = 2e6}});
    return model;
}

Model scaled_row(Real target)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 4.0)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = 1e7}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = target, .upper = target}});
    add_objective(model, 0, ObjectiveSense::Maximize);
    return model;
}

Model floored(Real cost)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 2.0)});
    model.add_functions(
        std::array{0.0, 0.0},
        std::array<Offset, 3>{0, 1, 2},
        {{.variable = 0, .coefficient = cost}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    add_objective(model, 0, cost < 0.0 ? ObjectiveSense::Maximize : ObjectiveSense::Minimize);
    return model;
}

}
