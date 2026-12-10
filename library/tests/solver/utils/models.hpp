#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

namespace biyos::test
{

Variable continuous(Real lower, Real upper) noexcept;
void add_objective(Model &model, Index function, ObjectiveSense sense);
Model quadratic(ObjectiveSense sense);
Model exponential();
Model upper_bound();
Model infeasible();
Model spread(Index count);
Model tied(Real upper);

}
