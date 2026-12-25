#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/form.hpp"

#include <span>
#include <vector>

namespace biyos::simplex::dual
{

class Solves
{
  public:
    explicit Solves(const Form &form);

    Next row(Factor &factor, Index position);
    void combine(std::span<const Index> header, Real sign) noexcept;
    Next column(Factor &factor, Index entering);
    Next flips(Factor &factor,
               const Bounds &bounds,
               std::span<const basis::Status> statuses,
               std::span<const Index> flipped);
    Next tau(Factor &factor);

    std::span<const Real> rho() const noexcept;
    std::span<const Real> row() const noexcept;
    std::span<const Real> direction() const noexcept;
    std::span<const Real> column() const noexcept;
    std::span<const Real> flips() const noexcept;
    std::span<const Real> tau() const noexcept;

  private:
    const Form &form_;
    std::vector<Real> rho_;
    std::vector<Real> row_;
    std::vector<Real> direction_;
    std::vector<Real> column_;
    std::vector<Real> flips_;
    std::vector<Real> tau_;
};

}
