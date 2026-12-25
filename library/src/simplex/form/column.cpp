#include "simplex/form/column.hpp"

#include "core/numeric/exact.hpp"
#include "core/numeric/zero.hpp"

#include <cmath>
#include <cstddef>

namespace biyos::simplex
{

namespace
{

struct Entries
{
    std::span<const Index> rows;
    std::span<const Real> values;
};

Entries entries_of(const Matrix &columns, Index variable) noexcept
{
    const std::span<const Index> rows = columns.pattern.column(variable);
    const Offset first = columns.pattern.starts()[to_size(variable)];
    return {.rows = rows, .values = std::span(columns.values).subspan(to_size(first), rows.size())};
}

}

void Sum::add(Real term) noexcept
{
    exact = exact && exact_sum(value, term);
    value += term;
    magnitude += std::abs(term);
    ++terms;
}

void Sum::add_product(Real a, Real b) noexcept
{
    const bool empty = is_zero(a) || is_zero(b);
    exact = exact && (empty || exact_product(a, b));
    add(empty ? 0.0 : a * b);
}

Noisy Sum::charged() const noexcept
{
    return {.value = value, .noise = Tolerances::rounding(magnitude, 0.0, terms)};
}

Noisy Sum::audited() const noexcept
{
    return exact ? Noisy{.value = value, .noise = 0.0} : charged();
}

Real Sum::reach() const noexcept
{
    const Noisy sum = audited();
    return std::abs(sum.value) + sum.noise;
}

void add_column(const Matrix &columns, Index variable, Real factor, std::span<Real> y) noexcept
{
    const Index width = columns.pattern.width();
    if (variable >= width)
    {
        y[to_size(variable - width)] -= factor;
        return;
    }
    const Entries entries = entries_of(columns, variable);
    for (std::size_t p = 0; p < entries.rows.size(); ++p)
    {
        y[to_size(entries.rows[p])] += factor * entries.values[p];
    }
}

Sum dot_column(const Matrix &columns, Index variable, std::span<const Real> y) noexcept
{
    const Index width = columns.pattern.width();
    Sum sum;
    if (variable >= width)
    {
        sum.add_product(-1.0, y[to_size(variable - width)]);
        return sum;
    }
    const Entries entries = entries_of(columns, variable);
    for (std::size_t p = 0; p < entries.rows.size(); ++p)
    {
        sum.add_product(entries.values[p], y[to_size(entries.rows[p])]);
    }
    return sum;
}

Real squared_norm(const Matrix &columns, Index variable) noexcept
{
    if (variable >= columns.pattern.width())
    {
        return 1.0;
    }
    Real sum = 0.0;
    for (const Real value : entries_of(columns, variable).values)
    {
        sum += value * value;
    }
    return sum;
}

}
