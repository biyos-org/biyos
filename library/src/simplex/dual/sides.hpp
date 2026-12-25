#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "simplex/form/form.hpp"
#include "simplex/ratio/ratio.hpp"

#include <vector>

namespace biyos::simplex::dual
{

basis::Status seated(Kind kind, basis::Status side, Real d) noexcept;
Kind held(Kind kind, basis::Status side) noexcept;
Real violation(Kind kind, Real d) noexcept;
Real value_at(const Bounds &bounds, Index variable, basis::Status side) noexcept;

class Sides
{
  public:
    explicit Sides(Index variables);

    void seat(const Bounds &bounds, Index variable, basis::Status side, Real room) noexcept;
    Limits limits() const noexcept;

  private:
    std::vector<Real> lower_;
    std::vector<Real> upper_;
    std::vector<Real> rooms_;
    std::vector<Real> widths_;
};

}
