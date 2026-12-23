#include "simplex/form/balance.hpp"

#include "core/numbers.hpp"
#include "simplex/form/form.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace biyos::simplex
{

namespace
{

constexpr Real kSettled = 0.5;
constexpr Real kPull = kSettled / std::numeric_limits<Real>::max_exponent;

struct Edges
{
    std::vector<std::size_t> rows;
    std::vector<std::size_t> columns;
    std::vector<Real> logs;
};

struct Krylov
{
    std::vector<Real> exponents;
    std::vector<Real> residual;
    std::vector<Real> preconditioned;
    std::vector<Real> direction;
    std::vector<Real> product;
    Real rho = 0.0;
};

bool measurable(Real value) noexcept
{
    const int kind = std::fpclassify(value);
    return kind == FP_NORMAL || kind == FP_SUBNORMAL;
}

Edges edges_of(const Form &form)
{
    const std::span<const Offset> starts = form.columns.pattern.starts();
    const std::span<const Index> rows = form.columns.pattern.rows();
    const auto n = to_size(form.n());
    Edges edges;
    for (std::size_t j = 0; j < n; ++j)
    {
        for (auto p = to_size(starts[j]); p < to_size(starts[j + 1]); ++p)
        {
            const Real value = form.columns.values[p];
            if (measurable(value))
            {
                edges.rows.push_back(n + to_size(rows[p]));
                edges.columns.push_back(j);
                edges.logs.push_back(std::log2(std::abs(value)));
            }
        }
    }
    return edges;
}

std::vector<Offset> counts_of(const Edges &edges, std::size_t size)
{
    std::vector<Offset> counts(size, 0);
    for (std::size_t e = 0; e < edges.logs.size(); ++e)
    {
        ++counts[edges.rows[e]];
        ++counts[edges.columns[e]];
    }
    return counts;
}

Krylov krylov_of(const Edges &edges, std::size_t size)
{
    Krylov krylov{.exponents = std::vector<Real>(size, 0.0),
                  .residual = std::vector<Real>(size, 0.0),
                  .preconditioned = std::vector<Real>(size, 0.0),
                  .direction = std::vector<Real>(size, 0.0),
                  .product = std::vector<Real>(size, 0.0)};
    for (std::size_t e = 0; e < edges.logs.size(); ++e)
    {
        krylov.residual[edges.rows[e]] -= edges.logs[e];
        krylov.residual[edges.columns[e]] += edges.logs[e];
    }
    return krylov;
}

void multiply(const Edges &edges,
              std::span<const Offset> counts,
              std::span<const Real> direction,
              std::span<Real> product) noexcept
{
    for (std::size_t l = 0; l < counts.size(); ++l)
    {
        product[l] = kPull * static_cast<Real>(counts[l]) * direction[l];
    }
    for (std::size_t e = 0; e < edges.logs.size(); ++e)
    {
        const Real difference = direction[edges.rows[e]] - direction[edges.columns[e]];
        product[edges.rows[e]] += difference;
        product[edges.columns[e]] -= difference;
    }
}

bool settled(Krylov &krylov, std::span<const Offset> counts) noexcept
{
    bool quiet = true;
    for (std::size_t l = 0; l < counts.size(); ++l)
    {
        const Real count = static_cast<Real>(counts[l]);
        const Real mean = counts[l] == 0 ? 0.0 : krylov.residual[l] / count;
        krylov.preconditioned[l] = mean;
        quiet = quiet && std::abs(mean) < kSettled;
    }
    return quiet;
}

Real dot(std::span<const Real> a, std::span<const Real> b) noexcept
{
    Real sum = 0.0;
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        sum += a[k] * b[k];
    }
    return sum;
}

bool advance(Krylov &krylov, const Edges &edges, std::span<const Offset> counts) noexcept
{
    multiply(edges, counts, krylov.direction, krylov.product);
    const Real length = krylov.rho / dot(krylov.direction, krylov.product);
    for (std::size_t l = 0; l < counts.size(); ++l)
    {
        krylov.exponents[l] += length * krylov.direction[l];
        krylov.residual[l] -= length * krylov.product[l];
    }
    if (settled(krylov, counts))
    {
        return false;
    }
    const Real next = dot(krylov.residual, krylov.preconditioned);
    const Real ratio = next / krylov.rho;
    krylov.rho = next;
    for (std::size_t l = 0; l < counts.size(); ++l)
    {
        krylov.direction[l] = krylov.preconditioned[l] + ratio * krylov.direction[l];
    }
    return true;
}

}

std::vector<Real> balance(const Form &form)
{
    const std::size_t size = to_size(form.n() + form.m());
    const Edges edges = edges_of(form);
    const std::vector<Offset> counts = counts_of(edges, size);
    Krylov krylov = krylov_of(edges, size);
    if (settled(krylov, counts))
    {
        return std::move(krylov.exponents);
    }
    krylov.direction = krylov.preconditioned;
    krylov.rho = dot(krylov.residual, krylov.preconditioned);
    for (std::size_t step = 0; step < size; ++step)
    {
        if (!advance(krylov, edges, counts))
        {
            break;
        }
    }
    return std::move(krylov.exponents);
}

}
