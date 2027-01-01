#include "solver/nlp/presolved.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"
#include "solver/nlp/build/problem.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

using presolve::kNone;

void add(Records &records, const presolve::Bounds &bounds)
{
    records.lower.push_back(bounds.lower);
    records.upper.push_back(bounds.upper);
    records.own.push_back(bounds.band);
}

void append(Records &records, ipm::Bounds bounds, Index from)
{
    for (auto k = to_size(from); k < bounds.lower.size(); ++k)
    {
        records.lower.push_back(bounds.lower[k]);
        records.upper.push_back(bounds.upper[k]);
        records.own.push_back(bounds.own[k]);
    }
}

std::vector<Index> kept_of(const presolve::Matrix &matrix, Index height)
{
    std::vector<Index> kept;
    for (Index i = 0; i < matrix.n_rows(); ++i)
    {
        if (matrix.row(i).kept)
        {
            kept.push_back(i);
        }
    }
    for (Index i = matrix.n_rows(); i < height; ++i)
    {
        kept.push_back(i);
    }
    return kept;
}

Real lower_of(Real reduced, Real box, Real problem) noexcept
{
    return identical(problem, box) ? reduced : (std::max)(reduced, problem);
}

Real upper_of(Real reduced, Real box, Real problem) noexcept
{
    return identical(problem, box) ? reduced : (std::min)(reduced, problem);
}

Records variables_of(const presolve::Matrix &matrix, ipm::Bounds bounds)
{
    Records records;
    for (Index j = 0; j < matrix.n_columns(); ++j)
    {
        const presolve::Column &column = matrix.column(j);
        const auto k = to_size(j);
        add(records,
            {.lower = lower_of(column.bounds.lower, column.box.lower, bounds.lower[k]),
             .upper = upper_of(column.bounds.upper, column.box.upper, bounds.upper[k]),
             .band = column.bounds.band});
    }
    append(records, bounds, matrix.n_columns());
    return records;
}

Records rows_of(const presolve::Matrix &matrix, std::span<const Index> kept, ipm::Bounds bounds)
{
    const std::size_t appended = bounds.lower.size() - to_size(matrix.n_rows());
    Records records;
    for (const Index i : kept.first(kept.size() - appended))
    {
        add(records, matrix.row(i).bounds);
    }
    append(records, bounds, matrix.n_rows());
    return records;
}

void gather(std::span<const Index> kept,
            std::span<const Real> rows,
            std::span<Real> values) noexcept
{
    for (std::size_t k = 0; k < kept.size(); ++k)
    {
        values[k] = rows[to_size(kept[k])];
    }
}

Multipliers forwarded(ipm::MultiplierStarts starts,
                      const presolve::Reduction &reduction,
                      const presolve::Engine &engine,
                      std::span<const Index> kept)
{
    std::vector<Real> rows(starts.rows.begin(), starts.rows.end());
    std::vector<Real> variables(starts.variables.begin(), starts.variables.end());
    engine.forward(reduction, {.rows = rows, .bounds = variables});
    std::vector<Real> gathered(kept.size());
    gather(kept, rows, gathered);
    return {.rows = std::move(gathered), .variables = std::move(variables)};
}

std::vector<Index> numbers_of(std::span<const Index> kept, Index height)
{
    std::vector<Index> numbers(to_size(height), kNone);
    for (std::size_t k = 0; k < kept.size(); ++k)
    {
        numbers[to_size(kept[k])] = to_index(k);
    }
    return numbers;
}

Mapped<linalg::Columns> jacobian_of(const linalg::Columns &full, std::span<const Index> kept)
{
    const std::vector<Index> numbers = numbers_of(kept, full.height());
    const std::span<const Offset> starts = full.starts();
    const std::span<const Index> rows = full.rows();
    std::vector<Offset> columns{0};
    std::vector<Index> numbered;
    std::vector<Offset> positions;
    for (std::size_t j = 0; j < to_size(full.width()); ++j)
    {
        for (Offset p = starts[j]; p < starts[j + 1]; ++p)
        {
            const Index number = numbers[to_size(rows[to_size(p)])];
            if (number != kNone)
            {
                numbered.push_back(number);
                positions.push_back(p);
            }
        }
        columns.push_back(to_offset(numbered.size()));
    }
    return {.pattern =
                linalg::Columns(to_index(kept.size()), std::move(columns), std::move(numbered)),
            .positions = std::move(positions)};
}

}

Presolved::Presolved(ipm::Problem &problem,
                     const presolve::Reduction &reduction,
                     const presolve::Engine &engine)
    : problem_(problem), reduction_(reduction), engine_(engine),
      kept_(kept_of(reduction.matrix, problem.shape().rows)),
      variables_(variables_of(reduction.matrix, problem.variable_bounds())),
      rows_(rows_of(reduction.matrix, kept_, problem.row_bounds())),
      multipliers_(forwarded(problem.multiplier_starts(), reduction, engine, kept_)),
      jacobian_(jacobian_of(problem.jacobian_pattern(), kept_)),
      values_(to_size(problem.shape().rows)),
      entries_(to_size(problem.jacobian_pattern().entries())),
      weights_(to_size(problem.shape().rows)), slopes_(to_size(problem.shape().variables)),
      removed_(to_size(problem.shape().rows))
{
}

ipm::Shape Presolved::shape() const
{
    return {.variables = to_index(variables_.lower.size()), .rows = to_index(kept_.size())};
}

ipm::Bounds Presolved::variable_bounds() const
{
    return {.lower = variables_.lower, .upper = variables_.upper, .own = variables_.own};
}

ipm::Bounds Presolved::row_bounds() const
{
    return {.lower = rows_.lower, .upper = rows_.upper, .own = rows_.own};
}

ipm::MultiplierStarts Presolved::multiplier_starts() const
{
    return {.rows = multipliers_.rows, .variables = multipliers_.variables};
}

const linalg::Columns &Presolved::jacobian_pattern() const
{
    return jacobian_.pattern;
}

const linalg::Pattern &Presolved::hessian_pattern() const
{
    return problem_.hessian_pattern();
}

Real Presolved::objective(std::span<const Real> x)
{
    return problem_.objective(x);
}

void Presolved::gradient(std::span<const Real> x, std::span<Real> g)
{
    problem_.gradient(x, g);
}

void Presolved::rows(std::span<const Real> x, std::span<Real> values)
{
    problem_.rows(x, values_);
    gather(kept_, values_, values);
}

Real Presolved::trial(std::span<const Real> x, std::span<Real> values)
{
    const Real value = problem_.trial(x, values_);
    gather(kept_, values_, values);
    return value;
}

void Presolved::jacobian(std::span<const Real> x, std::span<Real> values)
{
    problem_.jacobian(x, entries_);
    for (std::size_t p = 0; p < values.size(); ++p)
    {
        values[p] = entries_[to_size(jacobian_.positions[p])];
    }
}

void Presolved::hessian(std::span<const Real> x,
                        Real weight,
                        std::span<const Real> weights,
                        std::span<Real> values)
{
    scatter(weights, weights_);
    problem_.hessian(x, weight, weights_, values);
}

bool Presolved::weighted() const
{
    return problem_.weighted();
}

bool Presolved::reweight(const ipm::Standing &standing, std::span<const Real> x)
{
    std::ranges::copy(standing.slopes, slopes_.begin());
    std::ranges::fill(removed_, 0.0);
    const presolve::Box box{.lower = variables_.lower, .upper = variables_.upper};
    engine_.undo(reduction_, box, {.rows = removed_, .bounds = slopes_});
    ipm::Standing original = standing;
    original.slopes = slopes_;
    return problem_.reweight(original, x);
}

void Presolved::follow(const ipm::Bounds &box) noexcept
{
    problem_.follow(box);
}

std::vector<ipm::Extent> Presolved::extents(const ipm::Bounds &box) const
{
    return problem_.extents(box);
}

bool Presolved::linear() const
{
    return problem_.linear();
}

bool Presolved::affine() const
{
    return problem_.affine();
}

std::span<const ipm::Conic> Presolved::cones() const
{
    return problem_.cones();
}

ipm::Shape Presolved::original() const
{
    return problem_.shape();
}

void Presolved::scatter(std::span<const Real> kept, std::span<Real> rows) const noexcept
{
    std::ranges::fill(rows, 0.0);
    for (std::size_t k = 0; k < kept_.size(); ++k)
    {
        rows[to_size(kept_[k])] = kept[k];
    }
}

}
