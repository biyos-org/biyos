#include "solver/nlp/lagrangian.hpp"

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"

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
    problem_.jacobian(x, jacobian_);
    problem_.gradient(x, gradient_);
    linalg::multiply_transposed(problem_.jacobian_pattern(), jacobian_, rows, residual_);
    for (std::size_t j = 0; j < residual_.size(); ++j)
    {
        residual_[j] = gradient_[j] - residual_[j];
    }
    return residual_;
}

}
