#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

class Lagrangian
{
  public:
    explicit Lagrangian(ipm::Problem &problem);

    std::span<const Real> gradient(std::span<const Real> x);
    std::span<const Real> residual(std::span<const Real> x, std::span<const Real> rows);

  private:
    ipm::Problem &problem_;
    std::vector<Real> jacobian_;
    std::vector<Real> gradient_;
    std::vector<Real> residual_;
};

}
