#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

namespace biyos::test
{

constexpr Real kEdge = 5.0;
constexpr Index kWeibullRows = 99;
constexpr Real kUnderflow = 800.0;

Variable continuous(Real lower, Real upper) noexcept;
void add_objective(Model &model, Index function, ObjectiveSense sense);
Model quadratic(ObjectiveSense sense);
Model exponential();
Model upper_bound();
Model infeasible();
Model half_plane(Real upper);
Model costly();
Model spread(Index count);
Model dense(Index count);
Model tied(Real upper);
Model far_row(Real upper);
Model double_well();
Model heavy_row(Index fixed);
Model overflowing(Index *evaluations = nullptr);
Model weibull();
Model underflowing();

}
