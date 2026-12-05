#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

class Symmetric
{
  public:
    explicit Symmetric(const Matrix &matrix);
    Symmetric(const Pattern &pattern, std::span<const Real> values);
    Symmetric(Pattern &&pattern, std::span<const Real> values) = delete;

    void apply(std::span<const Real> x, std::span<Real> y) const;
    void apply_abs(std::span<const Real> x, std::span<Real> y) const;

  private:
    void product(std::span<const Real> x, std::span<Real> y, bool absolute) const;

    const Pattern &pattern_;
    std::span<const Real> values_;
};

}
