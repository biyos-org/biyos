#include "linalg/lu/solve.hpp"

#include "core/numeric/tolerances.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::linalg::lu
{

namespace
{

struct Sum
{
    Real value;
    Real magnitude;
    Offset terms;
};

Real denoised(Sum sum) noexcept
{
    const Real rounding = Tolerances::compounded(sum.terms) * sum.magnitude;
    const bool dropped = std::isfinite(sum.magnitude) && std::abs(sum.value) <= rounding;
    return dropped ? 0.0 : sum.value;
}

Real reduced(const Triangle &triangle, Index step, Real start, std::span<const Real> x) noexcept
{
    const std::span<const Index> indices = indices_of(triangle, step);
    const std::span<const Real> values = values_of(triangle, step);
    Sum sum{.value = start, .magnitude = std::abs(start), .terms = to_offset(indices.size()) + 1};
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        const Real product = values[k] * x[to_size(indices[k])];
        sum.value -= product;
        sum.magnitude += std::abs(product);
    }
    return denoised(sum);
}

void spread(const Triangle &triangle,
            Index step,
            Real value,
            std::span<Real> x,
            Scratch &scratch) noexcept
{
    const std::span<const Index> indices = indices_of(triangle, step);
    const std::span<const Real> values = values_of(triangle, step);
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        const Real product = values[k] * value;
        const std::size_t i = to_size(indices[k]);
        x[i] -= product;
        scratch.magnitudes[i] += std::abs(product);
        ++scratch.terms[i];
    }
}

void absolute(std::span<const Real> x, Scratch &scratch) noexcept
{
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        scratch.magnitudes[i] = std::abs(x[i]);
    }
    std::ranges::fill(scratch.terms, 1);
}

Real cleaned(std::span<Real> x, const Scratch &scratch, Index index) noexcept
{
    const std::size_t i = to_size(index);
    Real &value = x[i];
    value = denoised(
        Sum{.value = value, .magnitude = scratch.magnitudes[i], .terms = scratch.terms[i]});
    return value;
}

}

void solve(const Factors &factors, Scratch &scratch, std::span<Real> x)
{
    const Index steps = to_index(factors.pivots.size());
    absolute(x, scratch);
    for (Index k = 0; k < steps; ++k)
    {
        const Real value = cleaned(x, scratch, factors.rows[to_size(k)]);
        spread(factors.lower, k, value, x, scratch);
        scratch.values[to_size(k)] = value;
    }
    std::ranges::fill(x, 0.0);
    for (Index k = steps - 1; k >= 0; --k)
    {
        const std::size_t step = to_size(k);
        const Real sum = reduced(factors.upper, k, scratch.values[step], x);
        x[to_size(factors.positions[step])] = sum / factors.pivots[step];
    }
}

void solve_transposed(const Factors &factors, Scratch &scratch, std::span<Real> x)
{
    const Index steps = to_index(factors.pivots.size());
    absolute(x, scratch);
    for (Index k = 0; k < steps; ++k)
    {
        const std::size_t step = to_size(k);
        const Real value = cleaned(x, scratch, factors.positions[step]) / factors.pivots[step];
        spread(factors.upper, k, value, x, scratch);
        scratch.values[step] = value;
    }
    std::ranges::fill(x, 0.0);
    for (Index k = steps - 1; k >= 0; --k)
    {
        const std::size_t step = to_size(k);
        x[to_size(factors.rows[step])] = reduced(factors.lower, k, scratch.values[step], x);
    }
}

}
