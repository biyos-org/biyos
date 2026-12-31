#pragma once

#include "core/numbers.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/residual.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Judge
{
  public:
    struct Verdict
    {
        Backward backward;
        Real norm;
        bool accepted;
    };

    void reserve(Index size);
    void aim(const Residual &residual,
             std::span<const Real> b,
             std::span<const Real> leeway,
             Real target) noexcept;
    Verdict verdict(const Backward &backward, std::span<const Real> residual) const noexcept;
    std::span<const Real> units() const noexcept;

  private:
    std::vector<Real> units_;
    Real target_ = 0.0;
};

}
