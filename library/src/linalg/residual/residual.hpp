#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/sparse/block.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Residual
{
  public:
    explicit Residual(Index size);

    Index size() const noexcept;
    void weigh(const Operator &a);
    Backward measure(const Operator &a, std::span<const Real> b, std::span<const Real> x);
    void correct(const Inverse &inverse, std::span<Real> x, Timing timing);
    std::span<const Real> values() const noexcept;
    void scales(std::span<const Real> b, std::span<Real> out) const noexcept;

  private:
    Block residual_;
    std::vector<Real> absolute_;
    std::vector<Real> magnitude_;
    std::vector<Real> norms_;
};

}
