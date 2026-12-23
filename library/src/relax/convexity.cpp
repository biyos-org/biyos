#include "relax/convexity.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"
#include "relax/expressions.hpp"
#include "relax/quadratic.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

namespace biyos::relax
{

namespace
{

Curvature expression_curvature(const Model &model, const Shapes &shapes, Index function)
{
    const Offset root = model.roots(function, function + 1).front();
    return root == kNoRoot ? Curvature::Affine : shapes.curvature(root);
}

std::vector<Curvature> curvatures_of(const Model &model,
                                     const Registry &registry,
                                     const Lookup &lookup,
                                     Timing timing)
{
    const Shapes shapes = shapes_of(model, Tolerances(lookup));
    const std::unique_ptr<linalg::LinearSolver> solver =
        registry.select<linalg::LinearSolver>(lookup);
    const std::vector<bool> covered = covered_functions(model);
    std::vector<Curvature> curvatures(to_size(model.n_functions()), Curvature::Unknown);
    for (Index f = 0; f < model.n_functions(); ++f)
    {
        const Curvature expression = expression_curvature(model, shapes, f);
        if (covered[to_size(f)] || expression == Curvature::Unknown)
        {
            continue;
        }
        const auto terms = model.quadratic_terms(f, f + 1);
        curvatures[to_size(f)] = common(expression, quadratic_curvature(terms, *solver, timing));
    }
    return curvatures;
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

bool provable(Family family) noexcept
{
    switch (family)
    {
    case Family::Variable:
    case Family::Function:
    case Family::Constraint:
    case Family::Objective:
        return true;
    case Family::Indicator:
    case Family::SpecialOrderedSet:
    case Family::Cone:
    case Family::Complement:
        return false;
    }
    return false;
}

bool provable(const Model &model)
{
    const auto unproved = [&](Family family)
    { return !provable(family) && model.n_of(family) > 0; };
    if (std::ranges::any_of(kFamilies, unproved))
    {
        return false;
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        if (model.variable(j).kind != VariableKind::Continuous)
        {
            return false;
        }
    }
    return true;
}

bool proved(const Constraint &constraint, Sides sides) noexcept
{
    const bool lower = !bounded(constraint.lower) || sides.lower;
    return lower && (!bounded(constraint.upper) || sides.upper);
}

std::vector<Sides> sides_of(const Model &model, std::span<const Curvature> curvatures)
{
    std::vector<Sides> sides;
    sides.reserve(to_size(model.n_constraints()));
    for (const Constraint &constraint : model.constraints(0, model.n_constraints()))
    {
        const Curvature curvature = curvatures[to_size(constraint.function)];
        sides.push_back({.lower = is_concave(curvature), .upper = is_convex(curvature)});
    }
    return sides;
}

bool objective_proved(const Model &model, std::span<const Curvature> curvatures)
{
    if (model.n_objectives() != 1)
    {
        return model.n_objectives() == 0;
    }
    const Objective &objective = model.objective(0);
    return proved(objective, curvatures[to_size(objective.function)]);
}

bool model_proved(const Model &model, std::span<const Sides> sides, bool objective)
{
    if (!objective || !provable(model))
    {
        return false;
    }
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        if (!proved(model.constraint(i), sides[to_size(i)]))
        {
            return false;
        }
    }
    return true;
}

}

Convexity::Convexity(const Model &model,
                     const Registry &registry,
                     const Lookup &lookup,
                     Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "relax", "convexity");
    curvatures_ = curvatures_of(model, registry, lookup, timing);
    sides_ = sides_of(model, curvatures_);
    objective_ = objective_proved(model, curvatures_);
    convex_ = model_proved(model, sides_, objective_);
}

Curvature Convexity::curvature(Index function) const noexcept
{
    return curvatures_[to_size(function)];
}

Sides Convexity::sides(Index constraint) const noexcept
{
    return sides_[to_size(constraint)];
}

bool Convexity::objective() const noexcept
{
    return objective_;
}

bool Convexity::convex() const noexcept
{
    return convex_;
}

}
