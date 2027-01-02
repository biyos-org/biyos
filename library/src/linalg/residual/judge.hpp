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
    struct Leeway
    {
        std::span<const Real> floor;
        std::span<const Real> share;
    };

    struct Verdict
    {
        Backward backward;
        Real norm;
        bool accepted;
    };

    void reserve(Index size);
    void aim(const Residual &residual,
             std::span<const Real> b,
             const Leeway &leeway,
             Real target) noexcept;
    bool accepts(std::span<const Real> residual) const noexcept;
    Verdict verdict(const Backward &backward, std::span<const Real> residual) const noexcept;
    std::span<const Real> units() const noexcept;

  private:
    std::vector<Real> floor_;
    std::vector<Real> share_;
    std::vector<Real> units_;
};

}
