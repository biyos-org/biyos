#pragma once

#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"

#include <concepts>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

struct Weights
{
    Real objective;
    std::span<const Real> rows;
};

class Lagrangian
{
  public:
    explicit Lagrangian(ipm::Problem &problem);

    std::span<const Real> gradient(std::span<const Real> x);
    std::span<const Real> residual(std::span<const Real> x, std::span<const Real> rows);
    std::span<const Real> weighted(std::span<const Real> x, const Weights &weights);
    std::span<const Real> jacobian() const noexcept;

  private:
    template <std::predicate<std::size_t> Silent> void drop(Silent silent) noexcept;
    std::span<const Real> subtract(const Weights &weights) noexcept;

    ipm::Problem &problem_;
    std::vector<Real> jacobian_;
    std::vector<Real> gradient_;
    std::vector<Real> residual_;
};

}
