#pragma once

#include "cones/cone.hpp"
#include "core/numbers.hpp"

#include <span>

namespace biyos::cones
{

class Nonnegative final : public Cone
{
  public:
    explicit Nonnegative(Index dimension) noexcept;

    Index degree() const noexcept override;
    bool interior(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    Real barrier(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    void gradient(std::span<const Real> u,
                  std::span<Real> g,
                  std::span<Real> scratch) const noexcept override;
    void hessian(std::span<const Real> u,
                 std::span<Real> h,
                 std::span<Real> scratch) const noexcept override;
    void inverse_hessian(std::span<const Real> u,
                         std::span<Real> h,
                         std::span<Real> scratch) const noexcept override;
    void axis(std::span<Real> e) const noexcept override;
    Real margin(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    void conjugate(std::span<const Real> w,
                   std::span<Real> u,
                   std::span<Real> scratch) const noexcept override;

  private:
    Real distance(std::span<const Real> u,
                  std::span<const Real> du,
                  std::span<Real> scratch) const noexcept override;
};

}
