#include "simplex/dual/solves.hpp"

#include "core/numeric/finite.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/form/column.hpp"

#include <algorithm>
#include <cstddef>

namespace biyos::simplex::dual
{

namespace
{

using basis::Status;

Real width_of(const Bounds &bounds, Index variable, Status side) noexcept
{
    const Real width = bounds.upper[to_size(variable)] - bounds.lower[to_size(variable)];
    return side == Status::Lower ? width : -width;
}

}

Solves::Solves(const Form &form)
    : form_(form), rho_(form.constants.size(), 0.0), row_(form.bounds.lower.size(), 0.0),
      direction_(row_.size(), 0.0), column_(rho_.size(), 0.0), flips_(rho_.size(), 0.0),
      tau_(rho_.size(), 0.0)
{
}

Next Solves::row(Factor &factor, Index position)
{
    std::ranges::fill(rho_, 0.0);
    rho_[to_size(position)] = 1.0;
    return factor.solve_transposed(rho_);
}

void Solves::combine(std::span<const Index> header, Real sign) noexcept
{
    const std::size_t n = to_size(form_.n());
    linalg::multiply(form_.rows.pattern, form_.rows.values, rho_, std::span(row_).first(n));
    for (std::size_t i = 0; i < rho_.size(); ++i)
    {
        row_[n + i] = -rho_[i];
    }
    for (const Index j : header)
    {
        row_[to_size(j)] = 0.0;
    }
    for (std::size_t j = 0; j < row_.size(); ++j)
    {
        direction_[j] = -sign * row_[j];
    }
}

Next Solves::column(Factor &factor, Index entering)
{
    std::ranges::fill(column_, 0.0);
    add_column(form_.columns, entering, 1.0, column_);
    return factor.solve(column_);
}

Next Solves::flips(Factor &factor,
                   const Bounds &bounds,
                   std::span<const Status> statuses,
                   std::span<const Index> flipped)
{
    std::ranges::fill(flips_, 0.0);
    if (flipped.empty())
    {
        return Next::Continue;
    }
    for (const Index j : flipped)
    {
        const Real width = width_of(bounds, j, statuses[to_size(j)]);
        add_column(form_.columns, j, width, flips_);
    }
    return all_finite(flips_) ? factor.solve(flips_) : Next::Reject;
}

Next Solves::tau(Factor &factor)
{
    std::ranges::copy(rho_, tau_.begin());
    return factor.solve(tau_);
}

std::span<const Real> Solves::rho() const noexcept
{
    return rho_;
}

std::span<const Real> Solves::row() const noexcept
{
    return row_;
}

std::span<const Real> Solves::direction() const noexcept
{
    return direction_;
}

std::span<const Real> Solves::column() const noexcept
{
    return column_;
}

std::span<const Real> Solves::flips() const noexcept
{
    return flips_;
}

std::span<const Real> Solves::tau() const noexcept
{
    return tau_;
}

}
