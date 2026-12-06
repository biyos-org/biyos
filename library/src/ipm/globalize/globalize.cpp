#include "ipm/globalize/globalize.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/prepared.hpp"

#include <optional>

namespace biyos::ipm
{

void Globalization::prepare(Index iterations)
{
    do_prepare(iterations);
    prepared_ = true;
}

std::optional<Accepted> Globalization::accept(Trial &trial, Lengths lengths, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "globalize");
    check_prepared(prepared_, "globalize", "accept");
    return do_accept(trial, lengths, mu);
}

}
