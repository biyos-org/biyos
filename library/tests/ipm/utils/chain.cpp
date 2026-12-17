#include "chain.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "graphs.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Real kSlope = 2.0;
constexpr Real kCurve = 2.0 * kSlope;

linalg::Columns bidiagonal(Index size)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    for (Index j = 0; j < size; ++j)
    {
        rows.push_back(j);
        if (j + 1 < size)
        {
            rows.push_back(j + 1);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {size, std::move(starts), std::move(rows)};
}

}

Chain::Chain(Index size)
    : size_(size), lower_(to_size(size), -kInfinity), upper_(to_size(size), kInfinity),
      targets_(to_size(size), 0.0), own_(to_size(size)), jacobian_(bidiagonal(size)),
      hessian_(diagonal(size))
{
    targets_[0] = kSlope;
}

ipm::Shape Chain::shape() const
{
    return {.variables = size_, .rows = size_};
}

ipm::Bounds Chain::variable_bounds() const
{
    return {.lower = lower_, .upper = upper_, .own = own_};
}

ipm::Bounds Chain::row_bounds() const
{
    return {.lower = targets_, .upper = targets_, .own = own_};
}

ipm::MultiplierStarts Chain::multiplier_starts() const
{
    return {};
}

const linalg::Columns &Chain::jacobian_pattern() const
{
    return jacobian_;
}

const linalg::Pattern &Chain::hessian_pattern() const
{
    return hessian_;
}

Real Chain::objective(std::span<const Real>)
{
    return 0.0;
}

void Chain::gradient(std::span<const Real>, std::span<Real> g)
{
    std::ranges::fill(g, 0.0);
}

void Chain::rows(std::span<const Real> x, std::span<Real> values)
{
    values[0] = kSlope * x[0];
    for (std::size_t i = 1; i < x.size(); ++i)
    {
        values[i] = kSlope * (x[i] - x[i - 1] * x[i - 1]);
    }
}

void Chain::jacobian(std::span<const Real> x, std::span<Real> values)
{
    std::size_t p = 0;
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        values[p++] = kSlope;
        if (j + 1 < x.size())
        {
            values[p++] = -kCurve * x[j];
        }
    }
}

void Chain::hessian(std::span<const Real>,
                    Real,
                    std::span<const Real> weights,
                    std::span<Real> values)
{
    for (std::size_t j = 0; j + 1 < values.size(); ++j)
    {
        values[j] = -kCurve * weights[j + 1];
    }
    values.back() = 0.0;
}

}
