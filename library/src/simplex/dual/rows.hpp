#pragma once

#include "core/numbers.hpp"
#include "simplex/form/form.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::simplex::dual
{

Real excess_of(const Bounds &bounds, Index variable, Real x) noexcept;

class Rows
{
  public:
    explicit Rows(Index rows);

    void measure(const Bounds &bounds,
                 std::span<const Index> header,
                 std::span<const Real> x) noexcept;
    void charge(Index position, Real error) noexcept;
    void uncharge() noexcept;
    void keep(Index position) noexcept;
    void release(std::span<const Real> column, Real floor) noexcept;
    void clear() noexcept;

    std::span<const Real> excesses() const noexcept;
    Real sum() const noexcept;

  private:
    std::vector<Real> excesses_;
    std::vector<Real> errors_;
    std::vector<std::uint8_t> kept_;
    Real sum_ = 0.0;
};

}
