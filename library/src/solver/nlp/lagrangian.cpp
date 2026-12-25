#include "solver/nlp/lagrangian.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/zero.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <span>

namespace biyos::solver::nlp
{

Lagrangian::Lagrangian(ipm::Problem &problem)
    : problem_(problem), jacobian_(to_size(problem.jacobian_pattern().entries())),
      gradient_(to_size(problem.shape().variables)), residual_(gradient_.size())
{
}

std::span<const Real> Lagrangian::gradient(std::span<const Real> x)
{
    problem_.gradient(x, gradient_);
    return gradient_;
}

std::span<const Real> Lagrangian::residual(std::span<const Real> x, std::span<const Real> rows)
{
    problem_.gradient(x, gradient_);
    problem_.jacobian(x, jacobian_);
    const ipm::Bounds bounds = problem_.row_bounds();
    const auto free = [&](std::size_t i) { return !limited(bounds.lower[i], bounds.upper[i]); };
    drop([&](std::size_t i) { return free(i) && is_zero(rows[i]); });
    return subtract({.objective = 1.0, .rows = rows});
}

std::span<const Real> Lagrangian::weighted(std::span<const Real> x, const Weights &weights)
{
    std::ranges::fill(gradient_, 0.0);
    if (!is_zero(weights.objective))
    {
        problem_.gradient(x, gradient_);
    }
    problem_.jacobian(x, jacobian_);
    drop([&](std::size_t i) { return is_zero(weights.rows[i]); });
    return subtract(weights);
}

std::span<const Real> Lagrangian::jacobian() const noexcept
{
    return jacobian_;
}

template <std::predicate<std::size_t> Silent> void Lagrangian::drop(Silent silent) noexcept
{
    const std::span<const Index> positions = problem_.jacobian_pattern().rows();
    for (std::size_t p = 0; p < jacobian_.size(); ++p)
    {
        if (silent(to_size(positions[p])))
        {
            jacobian_[p] = 0.0;
        }
    }
}

std::span<const Real> Lagrangian::subtract(const Weights &weights) noexcept
{
    linalg::multiply_transposed(problem_.jacobian_pattern(), jacobian_, weights.rows, residual_);
    for (std::size_t j = 0; j < residual_.size(); ++j)
    {
        residual_[j] = weights.objective * gradient_[j] - residual_[j];
    }
    return residual_;
}

}
