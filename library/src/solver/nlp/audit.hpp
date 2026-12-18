#pragma once

#include "core/env/check.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

class Audit
{
  public:
    Audit(ipm::Problem &problem,
          const presolve::Matrix &matrix,
          const Lookup &lookup,
          Stream stream);

    void check(std::span<const Real> x);

  private:
    bool holds(Real value, const presolve::Bounds &bounds) const noexcept;
    void compare(Family family,
                 Index index,
                 Real value,
                 bool admitted,
                 const presolve::Bounds &user,
                 const presolve::Bounds &derived) const;

    ipm::Problem &problem_;
    const presolve::Matrix &matrix_;
    Tolerances tolerances_;
    Checker checker_;
    std::vector<Real> values_;
};

}
