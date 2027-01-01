#pragma once

#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/orthant.hpp"
#include "ipm/form/form.hpp"

#include <memory>
#include <span>
#include <vector>

namespace biyos::ipm
{

class Blocks
{
  public:
    explicit Blocks(const Form &form);

    void add(std::unique_ptr<Block> block);

    Index count() const noexcept;
    Index size() const noexcept;
    const Block &block(Index k) const noexcept;
    std::span<Real> slice(std::span<Real> all, Index k) const noexcept;
    std::span<const Real> slice(std::span<const Real> all, Index k) const noexcept;
    Duals duals(std::span<const Real> w) const noexcept;
    Index degree() const noexcept;

    void select(std::span<const Real> x, std::span<const Real> s, std::span<Real> u) const noexcept;
    void apply(std::span<const Real> dx,
               std::span<const Real> ds,
               std::span<Real> du) const noexcept;
    void subtract_transposed(std::span<const Real> w,
                             std::span<Real> x,
                             std::span<Real> s) const noexcept;
    void multiply_transposed(std::span<const Real> w,
                             std::span<Real> x,
                             std::span<Real> s) const noexcept;
    Real complementarity(std::span<const Real> u, std::span<const Real> w) const noexcept;
    Real average(std::span<const Real> u, std::span<const Real> w) const noexcept;
    Real centrality(std::span<const Real> u, std::span<const Real> w, Real average) const noexcept;
    Real barrier(std::span<const Real> u) const noexcept;
    Real magnitude(std::span<const Real> u) const noexcept;
    Real slope(std::span<const Real> u, std::span<const Real> du) const noexcept;
    void gaps(std::span<const Real> u,
              std::span<const Real> w,
              Real mu,
              std::span<Real> out) const noexcept;
    void rounding(std::span<const Real> u,
                  std::span<const Real> w,
                  std::span<Real> out) const noexcept;
    Index widen(std::span<Real> x, std::span<const Real> u, Real floor) noexcept;
    void loosen(const Form &form) noexcept;
    void tighten(const Form &form) noexcept;
    std::vector<Real> least(const Form &form, Real mu) const;
    std::vector<Index> take(std::span<const Real> z,
                            std::span<const Real> least,
                            std::span<Real> w) const;

  private:
    Orthant *orthant_;
    std::vector<std::unique_ptr<Block>> blocks_;
    std::vector<Index> starts_;
};

}
