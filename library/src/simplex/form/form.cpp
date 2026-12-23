#include "simplex/form/form.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "linalg/sparse/columns.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::simplex
{

namespace
{

bool sized(const Bounds &bounds, std::size_t variables) noexcept
{
    return bounds.lower.size() == variables && bounds.upper.size() == variables &&
           bounds.allowances.lower.size() == variables &&
           bounds.allowances.upper.size() == variables;
}

void check(const Matrix &columns,
           const Objective &objective,
           const Bounds &bounds,
           std::span<const Real> constants)
{
    const linalg::Columns &pattern = columns.pattern;
    const std::size_t variables = to_size(pattern.width() + pattern.height());
    const bool fits = columns.values.size() == to_size(pattern.entries()) &&
                      objective.costs.size() == to_size(pattern.width()) &&
                      constants.size() == to_size(pattern.height()) && sized(bounds, variables);
    if (!fits)
    {
        throw Error(ErrorKind::Internal, "simplex form", "the data do not match the matrix");
    }
}

std::vector<Offset> starts_of(const linalg::Columns &pattern)
{
    std::vector<Offset> starts(to_size(pattern.height()) + 1, 0);
    for (const Index i : pattern.rows())
    {
        ++starts[to_size(i) + 1];
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    return starts;
}

}

Index Form::m() const noexcept
{
    return columns.pattern.height();
}

Index Form::n() const noexcept
{
    return columns.pattern.width();
}

Form form_of(Matrix columns, Objective objective, Bounds bounds, std::vector<Real> constants)
{
    check(columns, objective, bounds, constants);
    Matrix rows = transposed(columns);
    const std::size_t variables = bounds.lower.size();
    return {.columns = std::move(columns),
            .rows = std::move(rows),
            .objective = std::move(objective),
            .bounds = std::move(bounds),
            .constants = std::move(constants),
            .exponents = std::vector<int>(variables, 0)};
}

Matrix transposed(const Matrix &matrix)
{
    const linalg::Columns &pattern = matrix.pattern;
    std::vector<Offset> starts = starts_of(pattern);
    std::vector<Offset> next(starts.begin(), starts.end() - 1);
    std::vector<Index> indices(to_size(pattern.entries()));
    std::vector<Real> values(indices.size());
    const std::span<const Offset> first = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    for (Index j = 0; j < pattern.width(); ++j)
    {
        for (Offset p = first[to_size(j)]; p < first[to_size(j) + 1]; ++p)
        {
            const std::size_t at = to_size(next[to_size(rows[to_size(p)])]++);
            indices[at] = j;
            values[at] = matrix.values[to_size(p)];
        }
    }
    return {.pattern = linalg::Columns(pattern.width(), std::move(starts), std::move(indices)),
            .values = std::move(values)};
}

Kind kind_of(Real lower, Real upper) noexcept
{
    if (pinned(lower, upper))
    {
        return Kind::Fixed;
    }
    if (bounded(lower))
    {
        return bounded(upper) ? Kind::Boxed : Kind::Lower;
    }
    return bounded(upper) ? Kind::Upper : Kind::Free;
}

}
