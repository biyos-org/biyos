#include "relax/prover.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"
#include "relax/components.hpp"
#include "relax/expressions.hpp"

#include <optional>

namespace biyos::relax
{

namespace
{

Curvature expression_curvature(const Model &model, const Shapes &shapes, Index function)
{
    const Offset root = model.roots(function, function + 1).front();
    return root == kNoRoot ? Curvature::Affine : shapes.curvature(root);
}

bool proved(const Objective &objective, Curvature curvature) noexcept
{
    switch (objective.sense)
    {
    case ObjectiveSense::Minimize:
        return is_convex(curvature);
    case ObjectiveSense::Maximize:
        return is_concave(curvature);
    }
    return false;
}

}

Prover::Prover(const Model &model,
               const Registry &registry,
               const Lookup &lookup,
               Timing timing,
               const Deadline *deadline)
    : model_(model), shapes_(shapes_of(model, Tolerances(lookup))),
      solver_(registry.select<linalg::LinearSolver>(lookup)),
      components_(model.n_variables(), *solver_, timing, deadline),
      covered_(covered_functions(model)), found_(to_size(model.n_functions()))
{
}

Curvature Prover::curvature(Index function)
{
    std::optional<Curvature> &found = found_[to_size(function)];
    if (!found)
    {
        found = prove(function);
    }
    return *found;
}

Sides Prover::sides(Index constraint)
{
    const Curvature found = curvature(model_.constraint(constraint).function);
    return {.lower = is_concave(found), .upper = is_convex(found)};
}

bool Prover::objective()
{
    if (model_.n_objectives() != 1)
    {
        return model_.n_objectives() == 0;
    }
    const Objective &objective = model_.objective(0);
    return proved(objective, curvature(objective.function));
}

Curvature Prover::prove(Index function)
{
    const Curvature expression = expression_curvature(model_, shapes_, function);
    if (covered_[to_size(function)] || expression == Curvature::Unknown)
    {
        return Curvature::Unknown;
    }
    const auto terms = model_.quadratic_terms(function, function + 1);
    return common(expression, components_.curvature(terms));
}

}
