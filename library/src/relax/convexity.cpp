#include "relax/convexity.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "model/model.hpp"
#include "relax/module.hpp"
#include "relax/prover.hpp"

#include <algorithm>
#include <span>
#include <vector>

namespace biyos::relax
{

namespace
{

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
                     Timing timing,
                     const Deadline &deadline)
{
    const Timer timer(timing.stream, timing.tree, kModule, "convexity");
    Prover prover(model, registry, lookup, timing, &deadline);
    curvatures_.reserve(to_size(model.n_functions()));
    for (Index f = 0; f < model.n_functions(); ++f)
    {
        curvatures_.push_back(prover.curvature(f));
    }
    sides_.reserve(to_size(model.n_constraints()));
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        sides_.push_back(prover.sides(i));
    }
    objective_ = prover.objective();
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
