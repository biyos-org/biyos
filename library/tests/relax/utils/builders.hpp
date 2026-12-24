#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::test
{

using Linear = std::vector<LinearTerm>;
using Quadratic = std::vector<QuadraticTerm>;

Variable continuous(Real lower, Real upper) noexcept;
Index add_function(Model &model, const Linear &linear, const Quadratic &quadratic);
Index add_expression(Model &model, Offset root, const Quadratic &quadratic);
Offset square(Model &model, Offset node);
Offset difference(Model &model, Offset left, Offset right);
void add_row(Model &model, Index function, Real lower, Real upper);
void add_objective(Model &model, Index function, ObjectiveSense sense);

}
