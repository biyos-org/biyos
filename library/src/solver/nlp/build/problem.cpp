#include "solver/nlp/build/problem.hpp"

#include "cones/kinds.hpp"
#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/lookup.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/forms/terms.hpp"
#include "expr/sparsity/reach.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "model/utils/linear.hpp"
#include "solver/mpcc/lift.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

Real sense_of(ObjectiveSense sense) noexcept
{
    switch (sense)
    {
    case ObjectiveSense::Minimize:
        return 1.0;
    case ObjectiveSense::Maximize:
        return -1.0;
    }
    return 1.0;
}

std::optional<Index> objective_of(const Model &model)
{
    if (model.n_objectives() == 0)
    {
        return std::nullopt;
    }
    return model.objective(0).function;
}

Real sense_of(const Model &model) noexcept
{
    return model.n_objectives() == 0 ? 1.0 : sense_of(model.objective(0).sense);
}

void add(Records &records, Real lower, Real upper, Band own)
{
    records.lower.push_back(lower);
    records.upper.push_back(upper);
    records.own.push_back(own);
}

Records model_variables(const Model &model)
{
    Records records;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        const Band own = band_of(model.tolerance_of(Family::Variable, j));
        add(records, variable.lower, variable.upper, own);
    }
    return records;
}

struct Term
{
    Index variable = 0;
    Real coefficient = 0.0;
    Real root = 0.0;
};

struct Lowering
{
    const Model &model;
    std::vector<bool> affine;
    Index first = 0;
    Lowered lowered;
};

Real root_of(Real coefficient, Real constant) noexcept
{
    return is_zero(constant) ? 0.0 : -constant / coefficient;
}

std::optional<Term> term_of(const Lowering &lowering, Index function)
{
    const Model &model = lowering.model;
    if (!lowering.affine[to_size(function)])
    {
        return std::nullopt;
    }
    std::optional<Term> found;
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        if (is_zero(term.coefficient))
        {
            continue;
        }
        if (found)
        {
            return std::nullopt;
        }
        const Real root = root_of(term.coefficient, model.constant(function));
        found = Term{.variable = term.variable, .coefficient = term.coefficient, .root = root};
    }
    return found && std::isfinite(found->root) ? found : std::nullopt;
}

Index add_row(Lowering &lowering, Index function, Real lower, Band own)
{
    Lowered &lowered = lowering.lowered;
    const Index row = lowering.first + to_index(lowered.functions.size());
    lowered.functions.push_back(function);
    add(lowered.rows, lower, kInfinity, own);
    return row;
}

void tighten(Records &variables, const Term &term)
{
    const std::size_t j = to_size(term.variable);
    if (term.coefficient > 0.0)
    {
        variables.lower[j] = (std::max)(variables.lower[j], term.root);
    }
    else
    {
        variables.upper[j] = (std::min)(variables.upper[j], term.root);
    }
}

Band cone_band(const Model &model, Index k)
{
    return band_of(model.tolerance_of(Family::Cone, k));
}

bool lowers(const Model &model, Index k)
{
    return orthant(model.cone_kinds(k, k + 1).front(),
                   model.cone_functions(k, k + 1).size(),
                   model.cone_parameters(k, k + 1).size());
}

void lower_orthant(Lowering &lowering, Index k)
{
    const Band own = cone_band(lowering.model, k);
    for (const Index function : lowering.model.cone_functions(k, k + 1))
    {
        if (const std::optional<Term> term = term_of(lowering, function))
        {
            tighten(lowering.lowered.variables, *term);
        }
        else
        {
            add_row(lowering, function, 0.0, own);
        }
    }
}

bool pinned_at(const Records &variables, Index j) noexcept
{
    return pinned(variables.lower[to_size(j)], variables.upper[to_size(j)]);
}

ipm::Member member_of(Lowering &lowering, Index function, Band own)
{
    const std::optional<Term> term = term_of(lowering, function);
    if (term && !pinned_at(lowering.lowered.variables, term->variable))
    {
        return {.carrier = ipm::Carrier::Variable,
                .index = term->variable,
                .sign = term->coefficient,
                .offset = term->root};
    }
    const Index row = add_row(lowering, function, -kInfinity, own);
    return {.carrier = ipm::Carrier::Row, .index = row, .sign = 1.0, .offset = 0.0};
}

ipm::Conic conic_of(Lowering &lowering, Index k)
{
    const Model &model = lowering.model;
    const Band own = cone_band(model, k);
    const std::span<const Real> parameters = model.cone_parameters(k, k + 1);
    ipm::Conic cone{.kind = model.cone_kinds(k, k + 1).front(),
                    .parameters = {parameters.begin(), parameters.end()},
                    .members = {}};
    for (const Index function : model.cone_functions(k, k + 1))
    {
        cone.members.push_back(member_of(lowering, function, own));
    }
    return cone;
}

Lowered lowered_of(const Model &model, const mpcc::Lift &lift)
{
    Lowering lowering{
        .model = model,
        .affine = affine_functions(model),
        .first = model.n_constraints() + to_index(lift.rows.size()),
        .lowered = {.variables = model_variables(model), .rows = {}, .functions = {}, .cones = {}}};
    for (Index k = 0; k < model.n_cones(); ++k)
    {
        if (lowers(model, k))
        {
            lower_orthant(lowering, k);
        }
    }
    for (Index k = 0; k < model.n_cones(); ++k)
    {
        if (!lowers(model, k))
        {
            lowering.lowered.cones.push_back(conic_of(lowering, k));
        }
    }
    return std::move(lowering.lowered);
}

Records variables_of(Records records, const mpcc::Lift &lift)
{
    for (const mpcc::Column &column : lift.columns)
    {
        add(records, column.lower, column.upper, column.own);
    }
    return records;
}

void append(Records &records, const Records &more)
{
    records.lower.insert(records.lower.end(), more.lower.begin(), more.lower.end());
    records.upper.insert(records.upper.end(), more.upper.begin(), more.upper.end());
    records.own.insert(records.own.end(), more.own.begin(), more.own.end());
}

Records rows_of(const Model &model, const mpcc::Lift &lift, const Records &internal)
{
    Records records;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Constraint &constraint = model.constraint(i);
        const Band own = band_of(model.tolerance_of(Family::Constraint, i));
        add(records, constraint.lower, constraint.upper, own);
    }
    for (const mpcc::Row &row : lift.rows)
    {
        add(records, row.lower, row.upper, row.own);
    }
    append(records, internal);
    return records;
}

std::vector<Index> functions_of(const Model &model,
                                const mpcc::Lift &lift,
                                std::span<const Index> internal)
{
    std::vector<Index> functions;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        functions.push_back(model.constraint(i).function);
    }
    for (const mpcc::Row &row : lift.rows)
    {
        functions.push_back(row.function);
    }
    functions.insert(functions.end(), internal.begin(), internal.end());
    return functions;
}

std::vector<mpcc::Unit> units_of(const mpcc::Lift &lift)
{
    std::vector<mpcc::Unit> units;
    for (const mpcc::Column &column : lift.columns)
    {
        units.push_back(column.unit);
    }
    return units;
}

std::vector<Offset> column_starts(const biyos::Pattern &pattern,
                                  std::span<const Index> functions,
                                  Index variables)
{
    std::vector<Offset> starts(to_size(variables) + 1, 0);
    for (const Index function : functions)
    {
        for (const Index j : slice(std::span(pattern.variables), pattern.starts, to_size(function)))
        {
            ++starts[to_size(j) + 1];
        }
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    return starts;
}

Mapped<linalg::Columns> jacobian_of(const biyos::Pattern &pattern,
                                    std::span<const Index> functions,
                                    Index variables,
                                    std::span<const mpcc::Unit> units)
{
    std::vector<Offset> starts = column_starts(pattern, functions, variables);
    std::vector<Offset> next(starts.begin(), starts.end() - 1);
    std::vector<Index> rows(to_size(starts.back()));
    std::vector<Offset> positions(rows.size());
    for (std::size_t i = 0; i < functions.size(); ++i)
    {
        const auto function = to_size(functions[i]);
        for (Offset p = pattern.starts[function]; p < pattern.starts[function + 1]; ++p)
        {
            const auto at = to_size(next[to_size(pattern.variables[to_size(p)])]++);
            rows[at] = to_index(i);
            positions[at] = p;
        }
    }
    for (const mpcc::Unit &unit : units)
    {
        rows.push_back(unit.row);
        starts.push_back(to_offset(rows.size()));
    }
    return {.pattern =
                linalg::Columns(to_index(functions.size()), std::move(starts), std::move(rows)),
            .positions = std::move(positions)};
}

std::span<const Index> column_of(const Lower &lower, const mpcc::Prefix &prefix, Index j)
{
    if (j >= prefix.variables)
    {
        return {};
    }
    return slice(std::span(lower.rows), lower.starts, to_size(j));
}

Padded hessian_of(const Lower &lower, const mpcc::Lift &lift)
{
    const Index variables = lift.prefix.variables + to_index(lift.columns.size());
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Offset> added;
    for (Index j = 0; j < variables; ++j)
    {
        const std::span<const Index> column = column_of(lower, lift.prefix, j);
        if (column.empty() || column.front() != j)
        {
            added.push_back(to_offset(rows.size()));
            rows.push_back(j);
        }
        rows.insert(rows.end(), column.begin(), column.end());
        starts.push_back(to_offset(rows.size()));
    }
    return {.pattern = linalg::Pattern(variables, std::move(starts), std::move(rows)),
            .added = std::move(added)};
}

void spread(std::span<Real> values, std::span<const Offset> added) noexcept
{
    std::size_t end = values.size();
    for (std::size_t k = added.size(); k-- > 0;)
    {
        const auto slot = to_size(added[k]);
        std::ranges::copy_backward(values.subspan(slot - k, end - slot - 1),
                                   values.first(end).end());
        values[slot] = 0.0;
        end = slot;
    }
}

bool fresh(const Cache &cache, std::span<const Real> x) noexcept
{
    return cache.valid && std::ranges::equal(cache.x, x, identical);
}

void remember(Cache &cache, std::span<const Real> x) noexcept
{
    std::ranges::copy(x, cache.x.begin());
    cache.valid = true;
}

Cache cache_of(std::size_t variables, std::size_t outputs)
{
    return {.x = std::vector<Real>(variables), .out = std::vector<Real>(outputs), .valid = false};
}

std::vector<Real> resolved(const Model &model, Family family, StartOf start_of)
{
    std::vector<Real> starts;
    for (Index k = 0; k < model.n_of(family); ++k)
    {
        const Real start = (model.*start_of)(family, k);
        starts.push_back(std::isnan(start) ? 0.0 : start);
    }
    return starts;
}

Multipliers multipliers_of(const Model &model, ipm::Shape shape)
{
    std::vector<Real> rows = multiplier_starts_of(model, Family::Constraint);
    std::vector<Real> variables = multiplier_starts_of(model, Family::Variable);
    rows.resize(to_size(shape.rows), 0.0);
    variables.resize(to_size(shape.variables), 0.0);
    return {.rows = std::move(rows), .variables = std::move(variables)};
}

}

std::vector<Real> starts_of(const Model &model, Family family)
{
    return resolved(model, family, &Model::start_of);
}

std::vector<Real> multiplier_starts_of(const Model &model, Family family)
{
    return resolved(model, family, &Model::multiplier_start_of);
}

Problem::Problem(const Model &model,
                 Evaluation &evaluation,
                 const Lookup &lookup,
                 const mpcc::Lift &lift)
    : Problem(model, evaluation, lookup, lift, lowered_of(model, lift))
{
}

Problem::Problem(const Model &model,
                 Evaluation &evaluation,
                 const Lookup &lookup,
                 const mpcc::Lift &lift,
                 Lowered lowered)
    : evaluation_(evaluation), lookup_(lookup), inputs_(to_size(lift.prefix.variables)),
      objective_(objective_of(model)), sense_(sense_of(model)),
      functions_(functions_of(model, lift, lowered.functions)),
      variables_(variables_of(std::move(lowered.variables), lift)),
      rows_(rows_of(model, lift, lowered.rows)), multipliers_(multipliers_of(model, shape())),
      units_(units_of(lift)),
      jacobian_(
          jacobian_of(evaluation.jacobian_pattern(), functions_, lift.prefix.variables, units_)),
      hessian_(hessian_of(evaluation.hessian_pattern(), lift)),
      values_(cache_of(inputs_, to_size(model.n_functions()))),
      derivatives_(cache_of(inputs_, evaluation.jacobian_pattern().variables.size())),
      weights_(to_size(model.n_functions())), cones_(std::move(lowered.cones))
{
}

Real Problem::sense() const noexcept
{
    return sense_;
}

Functions Problem::functions() const noexcept
{
    return {.objective = objective_, .rows = functions_};
}

ipm::Shape Problem::shape() const
{
    return {.variables = to_index(variables_.lower.size()), .rows = to_index(functions_.size())};
}

ipm::Bounds Problem::variable_bounds() const
{
    return {.lower = variables_.lower, .upper = variables_.upper, .own = variables_.own};
}

ipm::Bounds Problem::row_bounds() const
{
    return {.lower = rows_.lower, .upper = rows_.upper, .own = rows_.own};
}

ipm::MultiplierStarts Problem::multiplier_starts() const
{
    return {.rows = multipliers_.rows, .variables = multipliers_.variables};
}

const linalg::Columns &Problem::jacobian_pattern() const
{
    return jacobian_.pattern;
}

const linalg::Pattern &Problem::hessian_pattern() const
{
    return hessian_.pattern;
}

Real Problem::objective(std::span<const Real> x)
{
    if (!objective_)
    {
        return 0.0;
    }
    return sense_ * values_at(x)[to_size(*objective_)];
}

void Problem::gradient(std::span<const Real> x, std::span<Real> g)
{
    std::ranges::fill(g, 0.0);
    if (!objective_)
    {
        return;
    }
    const std::span<const Real> derivatives = jacobian_at(x);
    const biyos::Pattern &pattern = evaluation_.jacobian_pattern();
    const auto function = to_size(*objective_);
    for (Offset p = pattern.starts[function]; p < pattern.starts[function + 1]; ++p)
    {
        g[to_size(pattern.variables[to_size(p)])] += sense_ * derivatives[to_size(p)];
    }
}

void Problem::rows(std::span<const Real> x, std::span<Real> values)
{
    const std::span<const Real> f = values_at(x);
    for (std::size_t i = 0; i < functions_.size(); ++i)
    {
        values[i] = f[to_size(functions_[i])];
    }
    for (std::size_t k = 0; k < units_.size(); ++k)
    {
        values[to_size(units_[k].row)] += units_[k].coefficient * x[inputs_ + k];
    }
}

Real Problem::trial(std::span<const Real> x, std::span<Real> values)
{
    refresh(x, evaluation::Outputs::Unchecked);
    const Real value = objective(x);
    rows(x, values);
    values_.valid = all_finite(values_.out);
    return value;
}

void Problem::jacobian(std::span<const Real> x, std::span<Real> values)
{
    const std::span<const Real> derivatives = jacobian_at(x);
    const std::size_t evaluated = jacobian_.positions.size();
    for (std::size_t p = 0; p < evaluated; ++p)
    {
        values[p] = derivatives[to_size(jacobian_.positions[p])];
    }
    for (std::size_t k = 0; k < units_.size(); ++k)
    {
        values[evaluated + k] = units_[k].coefficient;
    }
}

void Problem::hessian(std::span<const Real> x,
                      Real weight,
                      std::span<const Real> weights,
                      std::span<Real> values)
{
    std::ranges::fill(weights_, 0.0);
    if (objective_)
    {
        weights_[to_size(*objective_)] += sense_ * weight;
    }
    for (std::size_t i = 0; i < functions_.size(); ++i)
    {
        weights_[to_size(functions_[i])] += weights[i];
    }
    const std::span<Real> evaluated = values.first(values.size() - hessian_.added.size());
    evaluation_.hessian(lookup_, {.x = x.first(inputs_), .w = weights_, .v = {}}, evaluated);
    spread(values, hessian_.added);
}

bool Problem::linear() const
{
    return evaluation_.hessian_pattern().rows.empty();
}

std::span<const ipm::Conic> Problem::cones() const
{
    return cones_;
}

void Problem::refresh(std::span<const Real> x, evaluation::Outputs outputs)
{
    const std::span<const Real> inputs = x.first(inputs_);
    if (!fresh(values_, inputs))
    {
        values_.valid = false;
        evaluation_.values(lookup_, inputs, values_.out, outputs);
        remember(values_, inputs);
    }
}

std::span<const Real> Problem::values_at(std::span<const Real> x)
{
    refresh(x, evaluation::Outputs::Checked);
    return values_.out;
}

std::span<const Real> Problem::jacobian_at(std::span<const Real> x)
{
    const std::span<const Real> inputs = x.first(inputs_);
    if (!fresh(derivatives_, inputs))
    {
        derivatives_.valid = false;
        evaluation_.jacobian(lookup_, inputs, derivatives_.out);
        remember(derivatives_, inputs);
    }
    return derivatives_.out;
}

}
