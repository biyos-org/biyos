#pragma once

#include "cones/cone.hpp"
#include "cones/wide.hpp"
#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::cones
{

struct Extent
{
    Wide head;
    Wide radius;

    Wide lower() const noexcept { return head - radius; }

    Wide upper() const noexcept { return head + radius; }
};

struct Split
{
    Real lower;
    Real upper;
};

struct Slope
{
    Wide rise;
    Wide tilt;
    Wide along;
    Wide across;
    Wide curvature;
};

class Quadratic : public Cone
{
  public:
    Quadratic(Index dimension, std::size_t heads) noexcept;

    Index degree() const noexcept override;
    Offset scratch_size() const noexcept override;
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
    void conjugate(std::span<const Real> w,
                   std::span<Real> u,
                   std::span<Real> scratch) const noexcept override;

  protected:
    Wide radius(std::span<const Real> u) const noexcept;

  private:
    virtual Wide head(std::span<const Real> u) const noexcept = 0;
    Real distance(std::span<const Real> u,
                  std::span<const Real> du,
                  std::span<Real> scratch) const noexcept override;

    Extent extent_of(std::span<const Real> u) const noexcept;
    Split split_of(std::span<const Real> u) const noexcept;
    Slope slope_of(std::span<const Real> u,
                   std::span<const Real> du,
                   const Extent &extent,
                   std::span<Real> scratch) const noexcept;
    std::size_t partner(std::size_t k) const noexcept;
    Real sign(std::size_t k) const noexcept;

    std::size_t heads_;
};

Wide eigenvalue(const Wide &first, const Wide &second, const Wide &cross) noexcept;

}
