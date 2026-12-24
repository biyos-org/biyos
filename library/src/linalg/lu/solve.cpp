#include "linalg/lu/solve.hpp"

#include "core/numeric/tolerances.hpp"

#include <algorithm>
#include <cmath>

namespace biyos::linalg::lu
{

namespace
{

Index index_of(Index index) noexcept
{
    return index;
}

Index index_of(Link link) noexcept
{
    return link.index;
}

Real denoised(Sum sum) noexcept
{
    const Real rounding = Tolerances::compounded(sum.terms) * sum.magnitude;
    const bool dropped = std::isfinite(sum.magnitude) && std::abs(sum.value) <= rounding;
    return dropped ? 0.0 : sum.value;
}

template <typename Entry>
Sum summed(std::span<const Entry> entries,
           std::span<const Real> values,
           Real start,
           std::span<const Real> x) noexcept
{
    Sum sum{.value = start, .magnitude = std::abs(start), .terms = to_offset(entries.size()) + 1};
    for (std::size_t k = 0; k < entries.size(); ++k)
    {
        const Real product = values[k] * x[to_size(index_of(entries[k]))];
        sum.value -= product;
        sum.magnitude += std::abs(product);
    }
    return sum;
}

template <typename Entry>
Real reduced(std::span<const Entry> entries,
             std::span<const Real> values,
             Real start,
             std::span<const Real> x) noexcept
{
    return denoised(summed(entries, values, start, x));
}

template <typename Entry>
void spread(std::span<const Entry> entries,
            std::span<const Real> values,
            Real value,
            std::span<Real> x,
            Scratch &scratch) noexcept
{
    for (std::size_t k = 0; k < entries.size(); ++k)
    {
        const Real product = values[k] * value;
        const std::size_t i = to_size(index_of(entries[k]));
        x[i] -= product;
        scratch.magnitudes[i] += std::abs(product);
        ++scratch.terms[i];
    }
}

void apply_etas(const Etas &etas, std::span<Real> y) noexcept
{
    for (std::size_t e = 0; e < etas.steps.size(); ++e)
    {
        const Index eta = to_index(e);
        Real &value = y[to_size(etas.steps[e])];
        value = reduced(indices_of(etas.file, eta), values_of(etas.file, eta), value, y);
    }
}

void apply_etas_transposed(const Etas &etas, Scratch &scratch) noexcept
{
    const std::span<Real> y = scratch.values;
    absolute(y, scratch);
    for (std::size_t e = etas.steps.size(); e-- > 0;)
    {
        const Index eta = to_index(e);
        const Real value = cleaned(y, scratch, etas.steps[e]);
        spread(indices_of(etas.file, eta), values_of(etas.file, eta), value, y, scratch);
    }
}

}

Sum sum_of(std::span<const Index> indices,
           std::span<const Real> values,
           Real start,
           std::span<const Real> x) noexcept
{
    return summed(indices, values, start, x);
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

void spread(const Upper &upper,
            Index step,
            Real value,
            std::span<Real> x,
            Scratch &scratch) noexcept
{
    spread(upper.rows.at<Link>(step), upper.rows.at<Real>(step), value, x, scratch);
}

void forward(Product product, Scratch &scratch, std::span<Real> x) noexcept
{
    const Factors &factors = product.factors;
    const Index steps = to_index(factors.pivots.size());
    absolute(x, scratch);
    for (Index k = 0; k < steps; ++k)
    {
        const Real value = cleaned(x, scratch, factors.rows[to_size(k)]);
        spread(indices_of(factors.lower, k), values_of(factors.lower, k), value, x, scratch);
        scratch.values[to_size(k)] = value;
    }
    std::ranges::fill(x, 0.0);
    apply_etas(product.etas, scratch.values);
}

void solve(Product product, Scratch &scratch, std::span<Real> x) noexcept
{
    const Upper &upper = product.upper;
    forward(product, scratch, x);
    for (std::size_t r = upper.order.size(); r-- > 0;)
    {
        const Index k = upper.order[r];
        const std::size_t step = to_size(k);
        const Real start = scratch.values[step];
        const Real sum = reduced(upper.rows.at<Link>(k), upper.rows.at<Real>(k), start, x);
        x[to_size(product.factors.positions[step])] = sum / upper.diagonal[step];
    }
}

void solve_transposed(Product product, Scratch &scratch, std::span<Real> x) noexcept
{
    const Factors &factors = product.factors;
    const Upper &upper = product.upper;
    absolute(x, scratch);
    for (const Index k : upper.order)
    {
        const std::size_t step = to_size(k);
        const Real value = cleaned(x, scratch, factors.positions[step]) / upper.diagonal[step];
        spread(upper, k, value, x, scratch);
        scratch.values[step] = value;
    }
    apply_etas_transposed(product.etas, scratch);
    std::ranges::fill(x, 0.0);
    for (Index k = to_index(factors.pivots.size()) - 1; k >= 0; --k)
    {
        const Real start = cleaned(scratch.values, scratch, k);
        x[to_size(factors.rows[to_size(k)])] =
            reduced(indices_of(factors.lower, k), values_of(factors.lower, k), start, x);
    }
}

}
