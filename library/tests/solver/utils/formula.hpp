#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <initializer_list>
#include <span>
#include <vector>

namespace biyos::test
{

using Nodes = std::span<const Offset>;
using Formula = Offset (*)(Model &model, Nodes x);

Offset constant(Model &model, Real value);
Offset unary(Model &model, int operation, Offset child);
Offset power(Model &model, Offset child, Real exponent);
Offset combined(Model &model, int operation, std::initializer_list<Offset> children);
Offset affine(Model &model,
              Real constant,
              std::initializer_list<Offset> children,
              std::initializer_list<Real> weights);

Model formula_model(const std::vector<Variable> &variables,
                    std::initializer_list<Formula> formulas,
                    std::span<const Constraint> rows = {});

}
