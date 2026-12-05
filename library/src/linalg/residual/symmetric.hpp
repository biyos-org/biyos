#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"

#include <span>

namespace biyos::linalg
{

class Symmetric
{
  public:
    explicit Symmetric(const Matrix &matrix) noexcept;

    void apply(std::span<const Real> x, std::span<Real> y) const;
    void apply_abs(std::span<const Real> x, std::span<Real> y) const;

  private:
    void product(std::span<const Real> x, std::span<Real> y, bool absolute) const;

    const Matrix &matrix_;
};

}
