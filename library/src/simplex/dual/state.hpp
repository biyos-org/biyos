#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/costs.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

#include <span>
#include <vector>

namespace biyos::simplex::dual
{

class State
{
  public:
    explicit State(const Form &form);

    Next price(const Costs &costs, const Basis &basis, Factor &factor);
    Next settle(const Stage &stage, const Basis &basis, Factor &factor);
    void slide(std::span<const Real> direction, std::span<const Real> rho, Real length) noexcept;
    void lower(std::span<const Index> header, std::span<const Real> column, Real factor) noexcept;
    void place(Index variable, Real value) noexcept;
    void charge(Index variable, Real value) noexcept;

    const Point &point() const noexcept;
    Real x(Index variable) const noexcept;
    Real d(Index variable) const noexcept;
    Real error(std::span<const Real> rho) const noexcept;
    Real noise(Real cost, Index variable) const noexcept;
    bool finite() const noexcept;
    Noisy objective(const Stage &stage) const noexcept;

  private:
    void audit(std::span<const Real> constants) noexcept;

    const Form &form_;
    Point point_;
    std::vector<Real> work_;
    std::vector<Real> errors_;
    std::vector<Real> travels_;
    Offset slides_ = 0;
};

}
