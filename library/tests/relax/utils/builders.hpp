#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"

#include <utility>
#include <vector>

namespace biyos::test
{

using Linear = std::vector<LinearTerm>;
using Quadratic = std::vector<QuadraticTerm>;
using Addends = std::vector<std::pair<Offset, Real>>;

Variable continuous(Real lower, Real upper) noexcept;
Model plane();
Index add_function(Model &model, const Linear &linear, const Quadratic &quadratic);
Index add_expression(Model &model, Offset root, const Quadratic &quadratic);
Offset leaf(Model &model, Index variable);
Offset sum(Model &model, Real constant, const Addends &addends);
Offset shifted(Model &model, Index variable);
Offset product(Model &model, const std::vector<Offset> &factors, Real scale = 1.0);
Offset square(Model &model, Offset node);
Offset difference(Model &model, Offset left, Offset right);
void add_row(Model &model, Index function, Real lower, Real upper);
void add_objective(Model &model, Index function, ObjectiveSense sense);

}
