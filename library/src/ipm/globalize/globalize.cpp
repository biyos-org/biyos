#include "ipm/globalize/globalize.hpp"

#include "core/timing/timer.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

namespace biyos::ipm
{

Accepted Globalization::accept(const Iterate &iterate,
                               const Iterate &direction,
                               Lengths lengths,
                               Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "globalize");
    return do_accept(iterate, direction, lengths);
}

}
