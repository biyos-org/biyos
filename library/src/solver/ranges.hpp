#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/problem.hpp"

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
    std::vector<bool> covered_;
    std::vector<Interval> box_;
    std::vector<Interval> nodes_;
};

bool crossed(const ipm::Bounds &box) noexcept;
bool vacant(const nlp::Problem &problem,
            const ipm::Bounds &box,
            Ranges &ranges,
            const Tolerances &tolerances,
            Timing timing);

}
