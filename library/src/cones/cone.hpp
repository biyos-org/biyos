#pragma once

#include "cones/kinds.hpp"
#include "core/numbers.hpp"

#include <memory>
#include <span>

namespace biyos::cones
{

class Cone
{
  public:
    explicit Cone(Index dimension) noexcept;
    Cone(const Cone &) = delete;
    Cone &operator=(const Cone &) = delete;
    virtual ~Cone() = default;

    Index dimension() const noexcept;
    Real step(std::span<const Real> u,
              std::span<const Real> du,
              Real fraction,
              std::span<Real> scratch) const noexcept;

    virtual Index degree() const noexcept = 0;
    virtual Offset scratch_size() const noexcept;
    virtual bool interior(std::span<const Real> u, std::span<Real> scratch) const noexcept = 0;
    virtual Real barrier(std::span<const Real> u, std::span<Real> scratch) const noexcept = 0;
    virtual void gradient(std::span<const Real> u,
                          std::span<Real> g,
                          std::span<Real> scratch) const noexcept = 0;
    virtual void hessian(std::span<const Real> u,
                         std::span<Real> h,
                         std::span<Real> scratch) const noexcept = 0;
    virtual void inverse_hessian(std::span<const Real> u,
                                 std::span<Real> h,
                                 std::span<Real> scratch) const noexcept = 0;
    virtual void axis(std::span<Real> e) const noexcept = 0;
    virtual Real margin(std::span<const Real> u, std::span<Real> scratch) const noexcept = 0;
    virtual void conjugate(std::span<const Real> w,
                           std::span<Real> u,
                           std::span<Real> scratch) const noexcept = 0;

  private:
    virtual Real distance(std::span<const Real> u,
                          std::span<const Real> du,
                          std::span<Real> scratch) const noexcept = 0;
    bool admits(std::span<const Real> u,
                std::span<const Real> du,
                Real alpha,
                std::span<Real> scratch) const noexcept;

    Index dimension_;
};

std::unique_ptr<Cone> make(ConeKind kind, Index dimension);
ConeKind dual(ConeKind kind) noexcept;

}
