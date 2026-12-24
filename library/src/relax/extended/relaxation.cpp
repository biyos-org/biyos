#include "relax/extended/relaxation.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "relax/extended/build.hpp"
#include "relax/extended/layout.hpp"
#include "relax/extended/scope.hpp"
#include "relax/module.hpp"

#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::relax
{

Relaxation::Relaxation(const Model &user, Layout layout)
    : layout_(std::move(layout)), model_(model_of(user, layout_)), updater_(layout_, model_)
{
    std::vector<Real> lower;
    std::vector<Real> upper;
    for (const Variable &variable : user.variables(0, user.n_variables()))
    {
        lower.push_back(variable.lower);
        upper.push_back(variable.upper);
    }
    updater_.apply(layout_, lower, upper, model_);
}

void Relaxation::update(std::span<const Real> lower, std::span<const Real> upper, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kModule, "update");
    updater_.apply(layout_, lower, upper, model_);
}

Relaxation relaxation_of(const Model &user,
                         const Registry &registry,
                         const Lookup &lookup,
                         Timing timing,
                         const Deadline *deadline)
{
    const Timer timer(timing.stream, timing.tree, kModule, "build");
    if (const std::optional<Error> error = refusal(user))
    {
        throw Error(*error);
    }
    const std::unique_ptr<linalg::LinearSolver> solver =
        registry.select<linalg::LinearSolver>(lookup);
    return {user, layout_of(user, *solver, timing, deadline)};
}

}
