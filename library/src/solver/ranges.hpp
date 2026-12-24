#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::solver
{

class Ranges
{
  public:
    explicit Ranges(const Model &model);

    void place(const ipm::Bounds &box, const Tolerances &tolerances);
    Interval of(Index function) const;

  private:
    const Model &model_;
    std::vector<Interval> box_;
    std::vector<Interval> nodes_;
};

}
