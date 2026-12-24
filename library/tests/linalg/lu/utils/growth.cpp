#include "growth.hpp"

#include <cmath>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::lu::Etas;
using linalg::lu::Factors;
using linalg::lu::indices_of;
using linalg::lu::Link;
using linalg::lu::Upper;
using linalg::lu::values_of;

Index roundings_of(const linalg::Lu &lu)
{
    const Index size = to_index(lu.factors().pivots.size());
    const Index updates = to_index(lu.updates().etas.steps.size());
    return (9 * updates + 7) * size + 2 * updates + 4;
}

std::vector<Real> upper_times(const Factors &factors, const Upper &upper, std::span<const Real> x)
{
    std::vector<Real> z(x.size(), 0.0);
    for (std::size_t k = 0; k < upper.diagonal.size(); ++k)
    {
        const Index step = to_index(k);
        const std::span<const Link> links = upper.rows.at<Link>(step);
        const std::span<const Real> values = upper.rows.at<Real>(step);
        Real sum = std::abs(upper.diagonal[k] * x[to_size(factors.positions[k])]);
        for (std::size_t q = 0; q < links.size(); ++q)
        {
            sum += std::abs(values[q] * x[to_size(links[q].index)]);
        }
        z[k] = sum;
    }
    return z;
}

void inverse_etas(const Etas &etas, std::vector<Real> &z)
{
    for (std::size_t e = etas.steps.size(); e-- > 0;)
    {
        const Index eta = to_index(e);
        const std::span<const Index> steps = indices_of(etas.file, eta);
        const std::span<const Real> values = values_of(etas.file, eta);
        for (std::size_t q = 0; q < steps.size(); ++q)
        {
            z[to_size(etas.steps[e])] += std::abs(values[q]) * z[to_size(steps[q])];
        }
    }
}

std::vector<Real> lower_times(const Factors &factors, std::span<const Real> z)
{
    std::vector<Real> g(z.size(), 0.0);
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        const Index step = to_index(k);
        const std::span<const Index> rows = indices_of(factors.lower, step);
        const std::span<const Real> values = values_of(factors.lower, step);
        g[to_size(factors.rows[k])] += z[k];
        for (std::size_t q = 0; q < rows.size(); ++q)
        {
            g[to_size(rows[q])] += std::abs(values[q]) * z[k];
        }
    }
    return g;
}

std::vector<Real> lower_transposed(const Factors &factors, std::span<const Real> y)
{
    std::vector<Real> z(y.size(), 0.0);
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        const Index step = to_index(k);
        const std::span<const Index> rows = indices_of(factors.lower, step);
        const std::span<const Real> values = values_of(factors.lower, step);
        Real sum = std::abs(y[to_size(factors.rows[k])]);
        for (std::size_t q = 0; q < rows.size(); ++q)
        {
            sum += std::abs(values[q] * y[to_size(rows[q])]);
        }
        z[k] = sum;
    }
    return z;
}

void inverse_etas_transposed(const Etas &etas, std::vector<Real> &z)
{
    for (std::size_t e = 0; e < etas.steps.size(); ++e)
    {
        const Index eta = to_index(e);
        const std::span<const Index> steps = indices_of(etas.file, eta);
        const std::span<const Real> values = values_of(etas.file, eta);
        const Real pivot = z[to_size(etas.steps[e])];
        for (std::size_t q = 0; q < steps.size(); ++q)
        {
            z[to_size(steps[q])] += std::abs(values[q]) * pivot;
        }
    }
}

std::vector<Real> upper_transposed(const Factors &factors,
                                   const Upper &upper,
                                   std::span<const Real> z)
{
    std::vector<Real> g(z.size(), 0.0);
    for (std::size_t k = 0; k < upper.diagonal.size(); ++k)
    {
        const Index step = to_index(k);
        const std::span<const Link> links = upper.rows.at<Link>(step);
        const std::span<const Real> values = upper.rows.at<Real>(step);
        g[to_size(factors.positions[k])] += std::abs(upper.diagonal[k]) * z[k];
        for (std::size_t q = 0; q < links.size(); ++q)
        {
            g[to_size(links[q].index)] += std::abs(values[q]) * z[k];
        }
    }
    return g;
}

}

Growth growth_of(const linalg::Lu &lu, std::span<const Real> x)
{
    const Factors &factors = lu.factors();
    std::vector<Real> z = upper_times(factors, lu.updates().upper, x);
    inverse_etas(lu.updates().etas, z);
    return Growth{.values = lower_times(factors, z), .roundings = roundings_of(lu)};
}

Growth transposed_growth_of(const linalg::Lu &lu, std::span<const Real> y)
{
    const Factors &factors = lu.factors();
    std::vector<Real> z = lower_transposed(factors, y);
    inverse_etas_transposed(lu.updates().etas, z);
    return Growth{.values = upper_transposed(factors, lu.updates().upper, z),
                  .roundings = roundings_of(lu)};
}

}
