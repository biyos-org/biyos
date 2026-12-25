#pragma once

#include "core/numbers.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/residual.hpp"

#include <cstddef>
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
        bool settled;
    };

    void reserve(Index size);
    void aim(const Residual &residual,
             std::span<const Real> b,
             std::span<const Real> leeway,
             Real target) noexcept;
    Verdict verdict(const Backward &backward, std::span<const Real> residual) const noexcept;
    bool accepts(const Verdict &verdict) const noexcept;
    Real stop() const noexcept;
    std::span<const Real> units() const noexcept;

  private:
    bool settled(std::size_t row, Real residual) const noexcept;

    std::vector<Real> scales_;
    std::vector<Real> allowed_;
    std::vector<Real> units_;
    Real stop_ = 0.0;
};

}
