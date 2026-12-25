#include "propagate/fbbt.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "propagate/notices.hpp"
#include "propagate/rows.hpp"
#include "propagate/sweep.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace biyos::propagate
{

namespace
{

bool stopped(const Deadline *deadline)
{
    return deadline != nullptr && deadline->reached();
}

}

Fbbt::Fbbt(const Model &model, const Lookup &lookup)
    : model_(model), tolerances_(lookup), passes_(lookup.get_int(Option::PropPasses)), rows_(model)
{
}

void Fbbt::check(const Bounds &box) const
{
    const auto size = to_size(model_.n_variables());
    if (box.lower.size() != size || box.upper.size() != size)
    {
        throw Error(ErrorKind::InvalidArgument, "box", "needs one bound pair per variable");
    }
    for (Index j = 0; j < model_.n_variables(); ++j)
    {
        const std::string_view fault = bound_fault(box.lower[to_size(j)], box.upper[to_size(j)]);
        if (!fault.empty())
        {
            refuse("variable", j, std::string(fault));
        }
    }
}

Tightening Fbbt::tighten(const Bounds &box, Timing timing, const Deadline *deadline) const
{
    check(box);
    const Timer timer(timing.stream, timing.tree, kModule, "fbbt");
    Sweep sweep(model_, rows_, tolerances_);
    std::optional<Proof> proof = sweep.start(box);
    Index pass = 0;
    while (!proof && pass < passes_ && !stopped(deadline))
    {
        const Step step = sweep.run();
        announce(timing.stream, ++pass, step);
        proof = step.proof;
        if (step.moved == 0)
        {
            break;
        }
    }
    if (proof)
    {
        report(timing.stream, model_, *proof);
        return {.empty = true, .passes = pass};
    }
    sweep.finish(box);
    return {.empty = false, .passes = pass};
}

}
