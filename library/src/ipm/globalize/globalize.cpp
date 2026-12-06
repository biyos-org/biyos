#include "ipm/globalize/globalize.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/prepared.hpp"

#include <optional>
#include <string_view>

namespace biyos::ipm
{

std::string_view name_of(Acceptance acceptance) noexcept
{
    switch (acceptance)
    {
    case Acceptance::None:
        return "none";
    case Acceptance::Objective:
        return "objective";
    case Acceptance::Feasibility:
        return "feasibility";
    }
    return {};
}

void Globalization::prepare(Index iterations, Real unit)
{
    do_prepare(iterations, unit);
    prepared_ = true;
}

std::optional<Accepted> Globalization::accept(Trial &trial, Lengths lengths, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "globalize");
    check_prepared(prepared_, "globalize", "accept");
    return do_accept(trial, lengths, mu);
}

void Globalization::reset()
{
    check_prepared(prepared_, "globalize", "reset");
    do_reset();
}

}
