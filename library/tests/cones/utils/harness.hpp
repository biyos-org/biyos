#pragma once

#include "cones/cone.hpp"
#include "core/numbers.hpp"
#include "points.hpp"

#include <memory>
#include <span>
#include <string>

namespace biyos::test
{

class Harness
{
  public:
    explicit Harness(const Shape &shape);

    const cones::Cone &cone() const noexcept;
    bool interior(std::span<const Real> u);
    Real barrier(std::span<const Real> u);
    Reals gradient(std::span<const Real> u);
    Reals hessian(std::span<const Real> u);
    Reals inverse_hessian(std::span<const Real> u);
    Reals axis();
    Real margin(std::span<const Real> u);
    Real step(std::span<const Real> u, std::span<const Real> du, Real fraction);
    Reals conjugate(std::span<const Real> w);
    bool guarded() const;

  private:
    std::span<Real> scratch() noexcept;

    std::unique_ptr<cones::Cone> cone_;
    Reals scratch_;
};

std::string label(const Shape &shape);
Shape dual_of(const Shape &shape);
Reals unit(Index dimension, Index k);
Reals negated(std::span<const Real> v);

}
