#include "io/nl/logical.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "expr/graph/node.hpp"
#include "model/model.hpp"

namespace biyos::nl
{

namespace
{

bool condition(const Model &model, Index function)
{
    const Offset root = model.roots(function, function + 1).front();
    return root != kNoRoot && is_condition(model.graph().op(root)) &&
           model.linear_terms(function, function + 1).empty() &&
           model.quadratic_terms(function, function + 1).empty() &&
           identical(model.constant(function), 0.0);
}

}

bool logical(const Model &model, const Constraint &constraint)
{
    return condition(model, constraint.function) && identical(constraint.lower, 1.0) &&
           identical(constraint.upper, 1.0);
}

}
