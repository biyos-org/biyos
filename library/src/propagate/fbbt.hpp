#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "propagate/rows.hpp"
#include "propagate/sweep.hpp"

namespace biyos::propagate
{

struct Tightening
{
    bool empty;
    Index passes;
};

class Fbbt
{
  public:
    Fbbt(const Model &model, const Lookup &lookup);

    Tightening tighten(const Bounds &box, Timing timing, const Deadline *deadline = nullptr) const;

  private:
    void check(const Bounds &box) const;

    const Model &model_;
    Tolerances tolerances_;
    Index passes_;
    Rows rows_;
};

}
