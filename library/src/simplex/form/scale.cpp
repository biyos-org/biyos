#include "simplex/form/scale.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "simplex/form/exponents.hpp"
#include "simplex/form/form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::simplex
{

namespace
{

void shift(std::span<const int> exponents, std::span<Real> values, int sign) noexcept
{
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        values[k] = std::ldexp(values[k], sign * exponents[k]);
    }
}

void shift_entries(Matrix &matrix,
                   std::span<const int> outer,
                   std::span<const int> inner,
                   int sign) noexcept
{
    const std::span<const Offset> starts = matrix.pattern.starts();
    const std::span<const Index> indices = matrix.pattern.rows();
    for (std::size_t j = 0; j < outer.size(); ++j)
    {
        for (auto p = to_size(starts[j]); p < to_size(starts[j + 1]); ++p)
        {
            const int exponent = inner[to_size(indices[p])] - outer[j];
            matrix.values[p] = std::ldexp(matrix.values[p], sign * exponent);
        }
    }
}

void shift_variables(const Form &form, std::span<Real> values, int sign)
{
    if (values.size() != form.exponents.size())
    {
        throw Error(ErrorKind::Internal, "simplex form", "the values do not match the variables");
    }
    shift(form.exponents, values, sign);
}

void apply(Form &form, std::span<const int> exponents, int sign) noexcept
{
    const std::span<const int> columns = exponents.first(to_size(form.n()));
    const std::span<const int> rows = exponents.subspan(to_size(form.n()));
    shift_entries(form.columns, columns, rows, sign);
    shift_entries(form.rows, rows, columns, -sign);
    shift(columns, form.objective.costs, -sign);
    shift(rows, form.constants, sign);
    shift(exponents, form.bounds.lower, sign);
    shift(exponents, form.bounds.upper, sign);
    shift(exponents, form.bounds.allowances.lower, sign);
    shift(exponents, form.bounds.allowances.upper, sign);
}

}

void scale(Form &form, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "simplex", "scale");
    const std::vector<int> exponents = exponents_of(form);
    apply(form, exponents, 1);
    for (std::size_t k = 0; k < exponents.size(); ++k)
    {
        form.exponents[k] += exponents[k];
    }
}

void unscale(Form &form) noexcept
{
    apply(form, form.exponents, -1);
    std::ranges::fill(form.exponents, 0);
}

void scale_primal(const Form &form, std::span<Real> values)
{
    shift_variables(form, values, 1);
}

void unscale_primal(const Form &form, std::span<Real> values)
{
    shift_variables(form, values, -1);
}

void scale_dual(const Form &form, std::span<Real> values)
{
    shift_variables(form, values, -1);
}

void unscale_dual(const Form &form, std::span<Real> values)
{
    shift_variables(form, values, 1);
}

}
