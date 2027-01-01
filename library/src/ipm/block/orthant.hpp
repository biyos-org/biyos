#pragma once

#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/form/form.hpp"

#include <array>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Duals
{
    std::span<const Real> zl;
    std::span<const Real> zu;
    std::span<const Real> vl;
    std::span<const Real> vu;
};

class Orthant final : public Block
{
  public:
    using Starts = std::array<Index, 5>;

    explicit Orthant(const Form &form);

    Duals duals(std::span<const Real> w) const noexcept;
    Index widen(std::span<Real> x, std::span<const Real> u, Real floor) noexcept;
    void loosen(const Form &form) noexcept;
    void tighten(const Form &form) noexcept;
    std::vector<Real> least(const Form &form, Real mu) const;
    std::vector<Index> take(std::span<const Real> z,
                            std::span<const Real> least,
                            std::span<Real> w) const;

    Index degree() const noexcept override;
    bool interior(std::span<const Real> u) const noexcept override;
    bool dual_interior(std::span<const Real> w) const noexcept override;
    Real step(std::span<const Real> u,
              std::span<const Real> du,
              Real fraction) const noexcept override;
    Real dual_step(std::span<const Real> w,
                   std::span<const Real> dw,
                   Real fraction) const noexcept override;
    Real complementarity(std::span<const Real> u, std::span<const Real> w) const noexcept override;
    Real centrality(std::span<const Real> u,
                    std::span<const Real> w,
                    Real average) const noexcept override;
    Real barrier(std::span<const Real> u) const noexcept override;
    Real magnitude(std::span<const Real> u) const noexcept override;
    Real slope(std::span<const Real> u, std::span<const Real> du) const noexcept override;
    void gaps(std::span<const Real> u,
              std::span<const Real> w,
              Real mu,
              std::span<Real> out) const noexcept override;
    void rounding(std::span<const Real> u,
                  std::span<const Real> w,
                  std::span<Real> out) const noexcept override;
    void scale(std::span<const Real> u,
               std::span<const Real> w,
               std::span<Real> values) const noexcept override;
    void right_side(std::span<const Real> u,
                    std::span<const Real> w,
                    Real mu,
                    std::span<Real> out) const noexcept override;
    void reset(std::span<const Real> u,
               Real mu,
               Real deviation,
               std::span<Real> w) const noexcept override;

  private:
    Orthant(const Form &form, const Starts &starts);

    Starts starts_;
    std::vector<Real> edges_;
    std::vector<bool> moved_;
};

}
