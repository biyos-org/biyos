#include "solver/judge.hpp"

#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/outcome.hpp"
#include "ipm/solve.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "model/model.hpp"
#include "solver/claim.hpp"
#include "solver/method.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver
{

namespace
{

using stopping::Report;

struct Ending
{
    TerminationStatus status;
    Claim claim;

    bool operator==(const Ending &) const = default;
};

constexpr Ending kSolved{.status = TerminationStatus::LocallySolved, .claim = Claim::Local};
constexpr Ending kMissed{.status = TerminationStatus::LocallyInfeasible, .claim = Claim::Local};
constexpr Ending kTrouble{.status = TerminationStatus::NumericalTrouble, .claim = Claim::None};

void describe(Event &event)
{
    event.module = kSolver.text();
    event.text = "the only point left cannot be judged";
}

void describe_return(Event &event)
{
    event.module = kSolver.text();
    event.text = "the solve finds no answer and meets points too large to judge, so it starts "
                 "again from the origin";
}

bool evaluated(ipm::Form &form, const ipm::Iterate &iterate, Timing timing)
{
    ipm::Values values = form.values();
    form.evaluate(iterate.x, values, timing);
    return !ipm::nonfinite(form, values);
}

bool finite(ipm::Problem &problem, std::span<const Real> x)
{
    std::vector<Real> rows(problem.row_bounds().lower.size());
    problem.rows(x, rows);
    return std::isfinite(problem.objective(x)) && all_finite(rows);
}

Ending ending_of(const Report &verified, ipm::Problem &problem, const Point &point)
{
    if (stopping::converged(verified))
    {
        return kSolved;
    }
    const stopping::Check &feasibility = check_of(verified, stopping::kFeasibility);
    const bool failed = feasibility.verdict == stopping::Verdict::Failed;
    return failed && finite(problem, point.x) ? kMissed : kTrouble;
}

std::optional<ipm::Outcome> judge(const Model &model,
                                  const Attempt &attempt,
                                  const Deadline &deadline,
                                  Timing timing)
{
    const auto &[form, problem, referee, exit, policy] = attempt;
    if (form.counts().variables != 0)
    {
        return std::nullopt;
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "judge");
    ipm::Iterate iterate(form.counts(), ipm::Blocks(form).size());
    if (!evaluated(form, iterate, timing))
    {
        return std::nullopt;
    }
    const Point &point = referee.recover(iterate);
    const Report verified = referee.verify(point, stopping::Misses::Excused).report;
    const Ending ending = ending_of(verified, problem, point);
    if (ending == kMissed && !refutable(model, problem.variable_bounds()))
    {
        return std::nullopt;
    }
    if (ending == kTrouble)
    {
        timing.stream.emit(EventKind::Message, EventLevel::Warning, describe);
    }
    stopping::Record record;
    record.iteration = 0;
    record.deadline = &deadline;
    Report report = policy.decide(record, timing);
    report.status = ending.status;
    report.claim = ending.claim;
    return ipm::Outcome{.iterate = std::move(iterate),
                        .report = std::move(report),
                        .misses = stopping::Misses::Excused};
}

ipm::Outcome run(const Attempt &attempt,
                 const Method &method,
                 const ipm::Departure &departure,
                 const Deadline &deadline,
                 Timing timing)
{
    return ipm::solve(attempt.form,
                      departure,
                      method.registry,
                      method.lookup,
                      method.preset,
                      deadline,
                      timing,
                      &attempt.exit);
}

std::vector<Real> origin_of(const Root &root, const Lookup &lookup)
{
    const std::vector<Real> zeros(to_size(root.lifted.prefix.variables));
    return mpcc::lift(root.model, root.evaluation, lookup, zeros).start;
}

bool usable(const Attempt &attempt,
            const Root &root,
            const Method &method,
            std::span<const Real> origin,
            Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "origin");
    const auto &[registry, lookup, preset] = method;
    const std::vector<Real> former =
        ipm::opening(attempt.form, root.lifted.start, registry, lookup, timing);
    const std::vector<Real> next = ipm::opening(attempt.form, origin, registry, lookup, timing);
    return !std::ranges::equal(former, next, identical) && root.problem.smooth(next);
}

bool claimed(const Attempt &attempt, const ipm::Outcome &outcome)
{
    if (outcome.report.claim != Claim::None)
    {
        return true;
    }
    const ipm::Ruling ruling = attempt.exit.judge(outcome.iterate);
    return ruling.accepted || ruling.excused;
}

bool adrift(const Attempt &attempt, const ipm::Outcome &outcome)
{
    return attempt.referee.distant() && stopping::limit_of(outcome.report) == nullptr &&
           !claimed(attempt, outcome);
}

}

ipm::Outcome outcome_of(const Attempt &attempt,
                        const Root &root,
                        const Method &method,
                        const Deadline &deadline,
                        Timing timing)
{
    if (std::optional<ipm::Outcome> judged = judge(root.model, attempt, deadline, timing))
    {
        return *std::move(judged);
    }
    return run(attempt, method, {.start = root.lifted.start}, deadline, timing);
}

ipm::Outcome retried(const Attempt &attempt,
                     const Root &root,
                     const Method &method,
                     ipm::Outcome first,
                     const Deadline &deadline,
                     Timing timing)
{
    if (!adrift(attempt, first))
    {
        return first;
    }
    attempt.form.reset(method.lookup);
    const std::vector<Real> origin = origin_of(root, method.lookup);
    if (!usable(attempt, root, method, origin, timing))
    {
        return first;
    }
    timing.stream.emit(EventKind::Message, EventLevel::Info, describe_return);
    ipm::Outcome second =
        run(attempt, method, {.start = origin, .first = first.iterations + 1}, deadline, timing);
    return claimed(attempt, second) ? second : ipm::resumed(std::move(first), second);
}

}
