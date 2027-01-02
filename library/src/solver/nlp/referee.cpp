#include "solver/nlp/referee.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/notices.hpp"
#include "presolve/reduction.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::solver::nlp
{

namespace
{

void describe(Event &event, std::string_view test)
{
    event.module = kSolver.text();
    event.text = "the recheck refuses the point on " + std::string(test);
}

void note_refusal(Stream stream, const stopping::Report &report) noexcept
{
    const stopping::Check *failed = stopping::failure_of(report);
    const std::string_view test = failed == nullptr ? "" : failed->name;
    const auto fill = [&](Event &event) { describe(event, test); };
    stream.emit(EventKind::Message, EventLevel::Debug, fill);
}

std::span<const stopping::Slot> final_slots(Stopping preset, const mpcc::Lift &lifted)
{
    return lifted.links.empty() ? stopping::slots_of(preset) : stopping::final_slots_of(preset);
}

presolve::Box box_of(const ipm::Form &form) noexcept
{
    const ipm::Box &box = form.original().variables.box;
    return {.lower = box.lower, .upper = box.upper};
}

void describe(Event &event, const Excuse &excuse)
{
    event.module = kSolver.text();
    event.text = "the convergence tests leave out the gain from bounds missed within tolerance";
    event.fields = {{"gain", text_of(excuse.gain)}, {"tol", text_of(excuse.allowed)}};
}

Real complementarity_threshold(const stopping::Report &report)
{
    const stopping::Check &check = check_of(report, stopping::kComplementarity);
    return check.verdict == stopping::Verdict::Skipped ? kInfinity : check.threshold;
}

bool has_ray(const stopping::Report &report) noexcept
{
    return stopping::detection_of(report) != nullptr ||
           report.status == TerminationStatus::LocallyInfeasible;
}

bool feasible(const stopping::Report &report)
{
    return check_of(report, stopping::kFeasibility).verdict == stopping::Verdict::Passed;
}

}

Policies policies_of(const Registry &registry,
                     const Lookup &lookup,
                     Stopping preset,
                     const mpcc::Lift &lifted)
{
    return {.accept = stopping::Policy(registry, lookup, preset),
            .final = stopping::Policy(registry, lookup, final_slots(preset, lifted))};
}

Referee::Referee(const ipm::Form &form,
                 Postsolve postsolve,
                 ipm::Problem &problem,
                 Recheck recheck,
                 const Lookup &lookup,
                 Policies &policies,
                 Timing timing)
    : problem_(problem), reduction_(postsolve.reduction), engine_(postsolve.engine),
      box_(box_of(form)), expansion_(form, postsolve.presolved),
      audit_(problem, postsolve.reduction.matrix, lookup, timing.stream),
      recheck_(std::move(recheck)), policies_(policies), timing_(timing)
{
}

ipm::Ruling Referee::judge(const ipm::Iterate &iterate)
{
    const Point &point = recover(iterate);
    const stopping::Report &report = verify(point, stopping::Misses::Counted, policies_.accept);
    ipm::Ruling ruling{.accepted = report.claim != Claim::None,
                       .threshold = complementarity_threshold(report)};
    if (ruling.accepted)
    {
        return ruling;
    }
    note_refusal(timing_.stream, report);
    const stopping::Report &excused = verify(point, stopping::Misses::Excused, policies_.accept);
    ruling.excused = excused.claim != Claim::None;
    distant_ = distant_ || recheck_.distant();
    return ruling;
}

std::optional<Real> Referee::share(const ipm::Iterate &iterate)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "share");
    Point point = recover(iterate);
    const std::optional<Trial> found = trial(point);
    hold(point, found && found->feasibility == stopping::Verdict::Passed);
    return recheck_.share(point);
}

bool Referee::distant() const noexcept
{
    return distant_;
}

const Point &Referee::recover(const ipm::Iterate &iterate)
{
    return restore(expand(iterate));
}

const Point &Referee::recover(const ipm::Outcome &outcome)
{
    return has_ray(outcome.report) ? witness(outcome.iterate) : recover(outcome.iterate);
}

const Point &Referee::witness(const ipm::Iterate &iterate)
{
    return restore(certificate(iterate));
}

const Point &Referee::restore(Point &point)
{
    const Timer timer(timing_.stream, timing_.tree, presolve::kModule, "postsolve");
    engine_.undo(reduction_, box_, {.rows = point.rows, .bounds = point.bounds});
    recheck_.hand_over(point);
    return point;
}

Point &Referee::expand(const ipm::Iterate &iterate)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "point");
    return expansion_.point_of(iterate);
}

Point &Referee::certificate(const ipm::Iterate &iterate)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "point");
    return expansion_.ray_of(iterate);
}

Verified Referee::verify(const Point &point, stopping::Misses misses)
{
    Verified counted{.report = verify(point, stopping::Misses::Counted, policies_.final)};
    if (misses == stopping::Misses::Counted || counted.report.claim != Claim::None)
    {
        return counted;
    }
    const Excuse excuse = recheck_.excuse();
    const stopping::Report &report = verify(point, misses, policies_.final);
    return report.claim == Claim::None ? counted : Verified{.report = report, .excuse = excuse};
}

const stopping::Report &Referee::verify(const Point &point,
                                        stopping::Misses misses,
                                        stopping::Policy &policy)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "verify");
    audit_.check(point.x);
    return recheck_.verify(point, misses, policy, timing_);
}

void Referee::note(const Excuse &excuse, EventLevel level) const noexcept
{
    const auto fill = [&](Event &event) { describe(event, excuse); };
    timing_.stream.emit(EventKind::Message, level, fill);
}

Real Referee::settle(Point &point, const stopping::Report &verified)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "settle");
    const Real objective = problem_.objective(point.x);
    return hold(point, feasible(verified)).value_or(objective);
}

std::optional<Real> Referee::hold(Point &point, bool passed)
{
    Point moved = point;
    clamp_into(problem_.variable_bounds(), moved.x);
    const std::optional<Trial> held = trial(moved);
    if (!held || (passed && held->feasibility != stopping::Verdict::Passed))
    {
        return std::nullopt;
    }
    point = std::move(moved);
    return held->objective;
}

std::optional<Trial> Referee::trial(const Point &point)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "feasibility");
    return recheck_.trial(point, policies_.final, timing_);
}

}
