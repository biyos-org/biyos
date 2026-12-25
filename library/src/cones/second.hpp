#pragma once

#include "cones/quadratic.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"

#include <span>

namespace biyos::cones
{

class SecondOrder final : public Quadratic
{
  public:
    explicit SecondOrder(Index dimension) noexcept;

    void axis(std::span<Real> e) const noexcept override;
    Real margin(std::span<const Real> u, std::span<Real> scratch) const noexcept override;

  private:
    Wide head(std::span<const Real> u) const noexcept override;
};

}
