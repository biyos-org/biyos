#include "solver/nlp/problem.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/sparsity/reach.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"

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

void add(Records &records, Real lower, Real upper, Tolerance tolerance)
{
    records.lower.push_back(lower);
    records.upper.push_back(upper);
    records.own.push_back(band_of(tolerance));
}

Records variables_of(const Model &model)
{
    Records records;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        add(records, variable.lower, variable.upper, model.tolerance_of(Family::Variable, j));
    }
    return records;
}

Records rows_of(const Model &model)
{
    Records records;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Constraint &constraint = model.constraint(i);
        add(records, constraint.lower, constraint.upper, model.tolerance_of(Family::Constraint, i));
    }
    return records;
}

std::vector<Index> functions_of(const Model &model)
{
    std::vector<Index> functions;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        functions.push_back(model.constraint(i).function);
    }
    return functions;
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
                                    Index variables)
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
    return {.pattern =
                linalg::Columns(to_index(functions.size()), std::move(starts), std::move(rows)),
            .positions = std::move(positions)};
}

Padded hessian_of(const Lower &lower, Index variables)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Offset> added;
    for (Index j = 0; j < variables; ++j)
    {
        const std::span<const Index> column =
            slice(std::span(lower.rows), lower.starts, to_size(j));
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

Multipliers multipliers_of(const Model &model)
{
    return {.rows = multiplier_starts_of(model, Family::Constraint),
            .variables = multiplier_starts_of(model, Family::Variable)};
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

Problem::Problem(const Model &model, Evaluation &evaluation, const Lookup &lookup)
    : evaluation_(evaluation), lookup_(lookup), objective_(objective_of(model)),
      sense_(sense_of(model)), functions_(functions_of(model)), variables_(variables_of(model)),
      rows_(rows_of(model)), multipliers_(multipliers_of(model)),
      jacobian_(jacobian_of(evaluation.jacobian_pattern(), functions_, model.n_variables())),
      hessian_(hessian_of(evaluation.hessian_pattern(), model.n_variables())),
      values_(cache_of(to_size(model.n_variables()), to_size(model.n_functions()))),
      derivatives_(
          cache_of(to_size(model.n_variables()), evaluation.jacobian_pattern().variables.size())),
      weights_(to_size(model.n_functions()))
{
}

Real Problem::sense() const noexcept
{
    return sense_;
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
    for (std::size_t p = 0; p < values.size(); ++p)
    {
        values[p] = derivatives[to_size(jacobian_.positions[p])];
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
    evaluation_.hessian(lookup_, {.x = x, .w = weights_, .v = {}}, evaluated);
    spread(values, hessian_.added);
}

bool Problem::linear() const
{
    return evaluation_.hessian_pattern().rows.empty();
}

void Problem::refresh(std::span<const Real> x, evaluation::Outputs outputs)
{
    if (!fresh(values_, x))
    {
        values_.valid = false;
        evaluation_.values(lookup_, x, values_.out, outputs);
        remember(values_, x);
    }
}

std::span<const Real> Problem::values_at(std::span<const Real> x)
{
    refresh(x, evaluation::Outputs::Checked);
    return values_.out;
}

std::span<const Real> Problem::jacobian_at(std::span<const Real> x)
{
    if (!fresh(derivatives_, x))
    {
        derivatives_.valid = false;
        evaluation_.jacobian(lookup_, x, derivatives_.out);
        remember(derivatives_, x);
    }
    return derivatives_.out;
}

}
