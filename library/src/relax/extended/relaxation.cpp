#include "relax/extended/relaxation.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "relax/extended/build.hpp"
#include "relax/extended/layout.hpp"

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
    const Timer timer(timing.stream, timing.tree, "relax", "update");
    updater_.apply(layout_, lower, upper, model_);
}

}
