#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Selection
{
    std::vector<Index> columns;
    std::vector<Real> signs;
    std::vector<Real> offsets;
};

template <typename T>
std::span<T> slice_of(std::span<T> all, std::span<const Index> starts, Index k) noexcept
{
    const std::size_t at = to_size(k);
    return all.subspan(to_size(starts[at]), to_size(starts[at + 1] - starts[at]));
}

void select(const Selection &selection,
            std::span<const Real> x,
            std::span<const Real> s,
            std::span<Real> u) noexcept;
void apply(const Selection &selection,
           std::span<const Real> dx,
           std::span<const Real> ds,
           std::span<Real> du) noexcept;
void subtract_transposed(const Selection &selection,
                         std::span<const Real> w,
                         std::span<Real> x,
                         std::span<Real> s) noexcept;

class Block
{
  public:
    Block(Selection selection, linalg::Pattern pattern);
    Block(const Block &) = delete;
    Block &operator=(const Block &) = delete;
    virtual ~Block() = default;

    Index size() const noexcept;
    const Selection &selection() const noexcept;
    const linalg::Pattern &pattern() const noexcept;
    void recover(std::span<const Real> sigma,
                 std::span<const Real> right,
                 std::span<const Real> du,
                 std::span<Real> dw) const;

    virtual Index degree() const noexcept = 0;
    virtual bool interior(std::span<const Real> u) const noexcept = 0;
    virtual bool dual_interior(std::span<const Real> w) const noexcept = 0;
    virtual Real step(std::span<const Real> u,
                      std::span<const Real> du,
                      Real fraction) const noexcept = 0;
    virtual Real dual_step(std::span<const Real> w,
                           std::span<const Real> dw,
                           Real fraction) const noexcept = 0;
    virtual Real complementarity(std::span<const Real> u,
                                 std::span<const Real> w) const noexcept = 0;
    virtual Real centrality(std::span<const Real> u,
                            std::span<const Real> w,
                            Real average) const noexcept = 0;
    virtual Real barrier(std::span<const Real> u) const noexcept = 0;
    virtual Real magnitude(std::span<const Real> u) const noexcept = 0;
    virtual Real slope(std::span<const Real> u, std::span<const Real> du) const noexcept = 0;
    virtual void gaps(std::span<const Real> u,
                      std::span<const Real> w,
                      Real mu,
                      std::span<Real> out) const noexcept = 0;
    virtual void rounding(std::span<const Real> u,
                          std::span<const Real> w,
                          std::span<Real> out) const noexcept = 0;
    virtual void scale(std::span<const Real> u,
                       std::span<const Real> w,
                       std::span<Real> values) const noexcept = 0;
    virtual void right_side(std::span<const Real> u,
                            std::span<const Real> w,
                            Real mu,
                            std::span<Real> out) const noexcept = 0;
    virtual void reset(std::span<const Real> u,
                       Real mu,
                       Real deviation,
                       std::span<Real> w) const noexcept = 0;

  protected:
    std::span<Real> offsets() noexcept;

  private:
    Selection selection_;
    linalg::Pattern pattern_;
};

}
