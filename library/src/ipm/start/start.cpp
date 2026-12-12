#include "ipm/start/start.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

void Start::point(const Form &form, std::span<const Real> start, Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().variables, start, iterate.x);
    do_point(form, iterate.x);
}

std::vector<Index> Start::complete(const Form &form,
                                   const Blocks &blocks,
                                   const Values &values,
                                   Iterate &iterate,
                                   Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().rows, values.rows, iterate.s);
    do_complete(form, values, iterate);
    std::vector<Real> bounds(iterate.x.size());
    reduce(form.layout().variables, form.original().multipliers.variables, bounds);
    return blocks.take(bounds, iterate.w);
}

}
