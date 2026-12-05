#include "ipm/start/start.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"

#include <span>

namespace biyos::ipm
{

void Start::point(const Form &form, std::span<const Real> start, Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().variables, start, iterate.x);
    do_point(form, iterate.x);
}

void Start::complete(const Form &form, const Values &values, Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "start");
    reduce(form.layout().rows, values.rows, iterate.s);
    do_complete(form, values, iterate);
}

}
