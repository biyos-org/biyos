#include "solver/nlp/confirm.hpp"

#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::solver::nlp
{

namespace
{

using stopping::Check;

bool refusing(const Check &check) noexcept
{
    return check.kind == stopping::Kind::Convergence && check.verdict != stopping::Verdict::Passed;
}

void describe(Event &event, std::string_view test)
{
    event.module = kSolver.text();
    event.text = "the recheck refuses the point on " + std::string(test);
}

void refused(Stream stream, const stopping::Report &report) noexcept
{
    const auto failed = std::ranges::find_if(report.checks, refusing);
    const std::string_view test = failed == report.checks.end() ? "" : failed->name;
    const auto fill = [&](Event &event) { describe(event, test); };
    stream.emit(EventKind::Message, EventLevel::Debug, fill);
}

}

Confirm::Confirm(const ipm::Form &form,
                 ipm::Problem &problem,
                 stopping::Policy policy,
                 Timing timing)
    : expansion_(form, problem), recheck_(problem), policy_(std::move(policy)), timing_(timing)
{
}

bool Confirm::accepts(const ipm::Iterate &iterate)
{
    const stopping::Report &report = verify(recover(iterate));
    if (report.claim != Claim::None)
    {
        return true;
    }
    refused(timing_.stream, report);
    return false;
}

const Point &Confirm::recover(const ipm::Iterate &iterate)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "point");
    return expansion_.point_of(iterate);
}

const stopping::Report &Confirm::verify(const Point &point)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "verify");
    return recheck_.verify(point, policy_, timing_);
}

}
