#include "presolve/matrix.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "model/utils/linear.hpp"

#include <span>
#include <vector>

namespace biyos::presolve
{

namespace
{

constexpr Origins kGiven{.lower = {.row = kNone, .reach = 0.0},
                         .upper = {.row = kNone, .reach = 0.0}};
constexpr Range kOpen{.lower = -kInfinity, .upper = kInfinity};

Bounds bounds_of(Real lower, Real upper, Tolerance tolerance) noexcept
{
    return {.lower = lower, .upper = upper, .band = band_of(tolerance)};
}

Limits limits_of(Real lower, Real upper, Tolerance tolerance) noexcept
{
    const Bounds bounds = bounds_of(lower, upper, tolerance);
    return {.bounds = bounds,
            .own = bounds.band,
            .box = {.lower = lower, .upper = upper},
            .edges = kOpen,
            .origins = kGiven};
}

std::vector<Column> columns_of(const Model &model)
{
    std::vector<Column> columns;
    columns.reserve(to_size(model.n_variables()));
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        const Tolerance tolerance = model.tolerance_of(Family::Variable, j);
        const Limits limits = limits_of(variable.lower, variable.upper, tolerance);
        columns.push_back({limits, kOpen, false});
    }
    return columns;
}

Lines across_of(const Model &model)
{
    Lines lines;
    lines.starts.reserve(to_size(model.n_constraints()) + 1);
    lines.starts.push_back(0);
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Index function = model.constraint(i).function;
        for (const LinearTerm &term : model.linear_terms(function, function + 1))
        {
            if (!is_zero(term.coefficient))
            {
                lines.entries.push_back({.index = term.variable, .coefficient = term.coefficient});
            }
        }
        lines.starts.push_back(to_offset(lines.entries.size()));
    }
    return lines;
}

Lines down_of(const Lines &across, Index n_columns)
{
    Lines lines;
    lines.starts.assign(to_size(n_columns) + 1, 0);
    for (const Entry &entry : across.entries)
    {
        ++lines.starts[to_size(entry.index) + 1];
    }
    for (std::size_t j = 0; j < to_size(n_columns); ++j)
    {
        lines.starts[j + 1] += lines.starts[j];
    }
    std::vector<Offset> next(lines.starts.begin(), lines.starts.end() - 1);
    lines.entries.resize(across.entries.size());
    for (std::size_t i = 0; i + 1 < across.starts.size(); ++i)
    {
        for (const Entry &entry : slice(std::span(across.entries), across.starts, i))
        {
            const auto slot = to_size(next[to_size(entry.index)]++);
            lines.entries[slot] = {.index = to_index(i), .coefficient = entry.coefficient};
        }
    }
    return lines;
}

std::vector<Row> rows_of(const Model &model, const Lines &across)
{
    const std::vector<bool> affine = affine_functions(model);
    std::vector<Row> rows;
    rows.reserve(to_size(model.n_constraints()));
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Constraint &constraint = model.constraint(i);
        const Tolerance tolerance = model.tolerance_of(Family::Constraint, i);
        const auto live =
            to_index(slice(std::span(across.entries), across.starts, to_size(i)).size());
        rows.push_back({.constant = model.constant(constraint.function),
                        .bounds = bounds_of(constraint.lower, constraint.upper, tolerance),
                        .live = live,
                        .affine = affine[to_size(constraint.function)],
                        .kept = true});
    }
    return rows;
}

}

Matrix::Matrix(const Model &model)
    : across_(across_of(model)), down_(down_of(across_, model.n_variables())),
      columns_(columns_of(model)), rows_(rows_of(model, across_))
{
}

Index Matrix::n_rows() const noexcept
{
    return to_index(rows_.size());
}

Index Matrix::n_columns() const noexcept
{
    return to_index(columns_.size());
}

Offset Matrix::n_entries() const noexcept
{
    return to_offset(across_.entries.size());
}

Index Matrix::n_removed() const noexcept
{
    return removed_;
}

Index Matrix::n_booked() const noexcept
{
    return booked_;
}

Index Matrix::n_tightened() const noexcept
{
    return tightened_;
}

Index Matrix::n_pinned() const noexcept
{
    return pinned_;
}

const Row &Matrix::row(Index i) const noexcept
{
    return rows_[to_size(i)];
}

const Column &Matrix::column(Index j) const noexcept
{
    return columns_[to_size(j)];
}

std::span<const Entry> Matrix::row_entries(Index i) const noexcept
{
    return slice(std::span<const Entry>(across_.entries), across_.starts, to_size(i));
}

std::span<const Entry> Matrix::column_entries(Index j) const noexcept
{
    return slice(std::span<const Entry>(down_.entries), down_.starts, to_size(j));
}

void Matrix::book(Index j) noexcept
{
    columns_[to_size(j)].booked = true;
    ++booked_;
    for (const Entry &entry : column_entries(j))
    {
        --rows_[to_size(entry.index)].live;
    }
}

void Matrix::remove(Index i) noexcept
{
    rows_[to_size(i)].kept = false;
    ++removed_;
}

void Matrix::restore(const Model &model)
{
    columns_ = columns_of(model);
    rows_ = rows_of(model, across_);
    removed_ = 0;
    booked_ = 0;
    tightened_ = 0;
    pinned_ = 0;
}

void Matrix::tighten_column(Index j,
                            const Bounds &bounds,
                            const Origins &origins,
                            Range edges) noexcept
{
    Column &column = columns_[to_size(j)];
    column.bounds = bounds;
    column.origins = origins;
    column.edges = edges;
    if (pinned(bounds.lower, bounds.upper))
    {
        ++pinned_;
    }
    else
    {
        ++tightened_;
    }
}

void Matrix::narrow_column(Index j, Band band, Range edges) noexcept
{
    Column &column = columns_[to_size(j)];
    column.bounds.band = band;
    column.edges = edges;
}

void Matrix::confine(Index j, Range extent) noexcept
{
    columns_[to_size(j)].extent = extent;
}

}
