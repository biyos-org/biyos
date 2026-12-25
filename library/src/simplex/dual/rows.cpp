#include "simplex/dual/rows.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual
{

Real excess_of(const Bounds &bounds, Index variable, Real x) noexcept
{
    const std::size_t j = to_size(variable);
    const Real below = bounds.lower[j] - x - bounds.allowances.lower[j];
    const Real above = x - bounds.upper[j] - bounds.allowances.upper[j];
    return (std::max)({0.0, below, above});
}

Rows::Rows(Index rows)
    : excesses_(to_size(rows), 0.0), errors_(to_size(rows), 0.0), kept_(to_size(rows), 0)
{
}

void Rows::measure(const Bounds &bounds,
                   std::span<const Index> header,
                   std::span<const Real> x) noexcept
{
    sum_ = 0.0;
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        const Real excess = excess_of(bounds, header[i], x[to_size(header[i])]);
        const bool passed = kept_[i] != 0 || excess <= errors_[i];
        excesses_[i] = passed ? 0.0 : excess;
        sum_ += excess;
    }
}

void Rows::charge(Index position, Real error) noexcept
{
    const std::size_t i = to_size(position);
    errors_[i] = error;
    excesses_[i] = 0.0;
}

void Rows::uncharge() noexcept
{
    std::ranges::fill(errors_, 0.0);
}

void Rows::keep(Index position) noexcept
{
    const std::size_t i = to_size(position);
    excesses_[i] = 0.0;
    kept_[i] = 1;
}

void Rows::release(std::span<const Real> column, Real floor) noexcept
{
    for (std::size_t i = 0; i < column.size(); ++i)
    {
        if (std::abs(column[i]) > floor)
        {
            kept_[i] = 0;
        }
    }
}

void Rows::clear() noexcept
{
    std::ranges::fill(kept_, std::uint8_t{0});
}

std::span<const Real> Rows::excesses() const noexcept
{
    return excesses_;
}

Real Rows::sum() const noexcept
{
    return sum_;
}

}
