#include "bounds.hpp"

#include "core/numeric/tolerances.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Deficiency;
using linalg::lu::Factors;
using linalg::lu::indices_of;
using linalg::lu::values_of;

constexpr Real kUnit = std::numeric_limits<Real>::epsilon() / 2.0;
constexpr Real kInverseSlack = 2.0;

struct Part
{
    Index index;
    Real value;
};

struct Residual
{
    std::vector<Real> value;
    std::vector<Real> scale;
};

std::vector<Part> parts_of(const linalg::lu::Triangle &triangle, Index step, Part diagonal)
{
    std::vector<Part> parts{diagonal};
    const std::span<const Index> indices = indices_of(triangle, step);
    const std::span<const Real> values = values_of(triangle, step);
    for (std::size_t k = 0; k < indices.size(); ++k)
    {
        parts.push_back(Part{.index = indices[k], .value = values[k]});
    }
    return parts;
}

std::vector<bool> marked(Index size, std::span<const Index> items)
{
    std::vector<bool> result(to_size(size), false);
    for (const Index item : items)
    {
        result[to_size(item)] = true;
    }
    return result;
}

std::vector<Real> magnitudes(std::span<const Real> x)
{
    std::vector<Real> result(x.size());
    std::ranges::transform(x, result.begin(), [](Real value) { return std::abs(value); });
    return result;
}

Residual residual_of(const Dense &matrix, Solved solved, bool transposed)
{
    const Dense magnitude = absolute(matrix);
    const std::vector<Real> x = magnitudes(solved.solution);
    std::vector<Real> value =
        transposed ? times_transposed(matrix, solved.solution) : times(matrix, solved.solution);
    std::vector<Real> scale = transposed ? times_transposed(magnitude, x) : times(magnitude, x);
    for (std::size_t i = 0; i < value.size(); ++i)
    {
        value[i] = solved.rhs[i] - value[i];
        scale[i] += std::abs(solved.rhs[i]);
    }
    return Residual{.value = std::move(value), .scale = std::move(scale)};
}

Index exceeded(const Residual &residual, const Growth &growth, const std::vector<bool> &skipped)
{
    const Index size = to_index(residual.value.size());
    const Real factor = gamma(growth.roundings);
    const Real computed = gamma(size + 1);
    Index count = 0;
    for (std::size_t i = 0; i < residual.value.size(); ++i)
    {
        const Real bound = factor * growth.values[i] + computed * residual.scale[i];
        if (!skipped[i] && std::abs(residual.value[i]) > bound)
        {
            ++count;
        }
    }
    return count;
}

Index fresh_roundings(Index size)
{
    return 5 * size + 4;
}

Real largest_in(const Dense &matrix, Index j)
{
    Real largest = 0.0;
    for (Index i = 0; i < matrix.size; ++i)
    {
        largest = (std::max)(largest, std::abs(matrix.at(i, j)));
    }
    return largest;
}

Dense magnitude_of(const Partial &partial)
{
    const Dense &lu = partial.lu;
    Dense result = zeros(lu.size);
    for (Index k = 0; k < lu.size; ++k)
    {
        for (Index j = 0; j < lu.size; ++j)
        {
            Real sum = 0.0;
            for (Index q = 0; q <= (std::min)(k, j); ++q)
            {
                const Real lower = q == k ? 1.0 : std::abs(lu.at(k, q));
                sum += lower * std::abs(lu.at(q, j));
            }
            result.at(partial.rows[to_size(k)], j) = sum;
        }
    }
    return result;
}

Agreement agreement(const Basis &basis, Solved solved, bool transposed)
{
    const Dense matrix = dense_of(basis);
    const Partial partial = partial_of(matrix);
    const std::vector<Real> dense =
        transposed ? solve_dense_transposed(partial, solved.rhs) : solve_dense(partial, solved.rhs);
    const Dense inverse = absolute(inverse_of(partial));
    const Residual sparse_residual = residual_of(matrix, solved, transposed);
    const Residual dense_residual =
        residual_of(matrix, Solved{.rhs = solved.rhs, .solution = dense}, transposed);
    const Real computed = gamma(matrix.size + 1);
    std::vector<Real> weight(to_size(matrix.size));
    for (std::size_t i = 0; i < weight.size(); ++i)
    {
        const Real scales = sparse_residual.scale[i] + dense_residual.scale[i];
        weight[i] = std::abs(sparse_residual.value[i]) + std::abs(dense_residual.value[i]) +
                    computed * scales;
    }
    const std::vector<Real> bound =
        transposed ? times_transposed(inverse, weight) : times(inverse, weight);
    Agreement result{.violations = 0, .condition = 0.0};
    for (std::size_t i = 0; i < bound.size(); ++i)
    {
        if (std::abs(solved.solution[i] - dense[i]) > kInverseSlack * bound[i])
        {
            ++result.violations;
        }
    }
    const std::vector<Real> ones(to_size(matrix.size), 1.0);
    const Dense growth = magnitude_of(partial);
    const std::vector<Real> sums = transposed
                                       ? times_transposed(inverse, times_transposed(growth, ones))
                                       : times(inverse, times(growth, ones));
    result.condition = (std::ranges::max)(sums);
    return result;
}

}

Real gamma(Index k)
{
    const Real n = k * kUnit;
    return n / (1.0 - n);
}

Product product_of(const Factors &factors, Index size)
{
    Product product{.value = zeros(size), .magnitude = zeros(size)};
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        const Index step = to_index(k);
        const std::vector<Part> lower =
            parts_of(factors.lower, step, Part{.index = factors.rows[k], .value = 1.0});
        const std::vector<Part> upper =
            parts_of(factors.upper,
                     step,
                     Part{.index = factors.positions[k], .value = factors.pivots[k]});
        for (const Part l : lower)
        {
            for (const Part u : upper)
            {
                product.value.at(l.index, u.index) += l.value * u.value;
                product.magnitude.at(l.index, u.index) += std::abs(l.value * u.value);
            }
        }
    }
    return product;
}

Index factor_violations(const Basis &basis,
                        const Factors &factors,
                        const Deficiency &deficiency,
                        Real small)
{
    const Index size = basis.columns.height();
    const Dense matrix = dense_of(basis);
    const Product product = product_of(factors, size);
    const std::vector<bool> rejected = marked(size, deficiency.rejected);
    const Real factor = gamma(2 * size);
    Index count = 0;
    for (Index t = 0; t < size; ++t)
    {
        const bool logical = basis.chosen[to_size(t)] >= basis.columns.width();
        const bool dropped = rejected[to_size(t)];
        const Real floor = dropped ? Tolerances::pivot_floor(small, largest_in(matrix, t)) : 0.0;
        for (Index i = 0; i < size && !(dropped && logical); ++i)
        {
            const Real error = std::abs(matrix.at(i, t) - product.value.at(i, t));
            if (error > floor + factor * product.magnitude.at(i, t))
            {
                ++count;
            }
        }
    }
    return count;
}

Index multiplier_violations(const Factors &factors, Real u)
{
    const Real limit = (1.0 + gamma(3)) / u;
    Index count = 0;
    for (std::size_t k = 0; k < factors.pivots.size(); ++k)
    {
        const Index step = to_index(k);
        if (indices_of(factors.upper, step).empty())
        {
            continue;
        }
        for (const Real l : values_of(factors.lower, step))
        {
            if (std::abs(l) > limit)
            {
                ++count;
            }
        }
    }
    return count;
}

Index residual_violations(const Basis &basis,
                          const Factors &factors,
                          const Deficiency &deficiency,
                          Solved solved)
{
    const Index size = basis.columns.height();
    const Product product = product_of(factors, size);
    const Growth growth{.values = times(product.magnitude, magnitudes(solved.solution)),
                        .roundings = fresh_roundings(size)};
    const Residual residual = residual_of(dense_of(basis), solved, false);
    return exceeded(residual, growth, marked(size, deficiency.unpivoted));
}

Index transposed_violations(const Basis &basis,
                            const Factors &factors,
                            const Deficiency &deficiency,
                            Solved solved)
{
    const Index size = basis.columns.height();
    const Product product = product_of(factors, size);
    const Growth growth{.values = times_transposed(product.magnitude, magnitudes(solved.solution)),
                        .roundings = fresh_roundings(size)};
    const Residual residual = residual_of(dense_of(basis), solved, true);
    return exceeded(residual, growth, marked(size, deficiency.rejected));
}

Index residual_violations(const Basis &basis, Solved solved, const Growth &growth)
{
    const Residual residual = residual_of(dense_of(basis), solved, false);
    return exceeded(residual, growth, marked(basis.columns.height(), {}));
}

Index transposed_violations(const Basis &basis, Solved solved, const Growth &growth)
{
    const Residual residual = residual_of(dense_of(basis), solved, true);
    return exceeded(residual, growth, marked(basis.columns.height(), {}));
}

Agreement agreement_of(const Basis &basis, Solved solved)
{
    return agreement(basis, solved, false);
}

Agreement transposed_agreement_of(const Basis &basis, Solved solved)
{
    return agreement(basis, solved, true);
}

}
