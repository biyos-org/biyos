#include "solver/judge.hpp"

#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/outcome.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "model/model.hpp"
#include "solver/claim.hpp"
#include "solver/method.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"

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
                                  ipm::Form &form,
                                  ipm::Problem &problem,
                                  nlp::Referee &referee,
                                  stopping::Policy &policy,
                                  const Deadline &deadline,
                                  Timing timing)
{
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
    const Ending ending = ending_of(referee.verify(point), problem, point);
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
    return ipm::Outcome{.iterate = std::move(iterate), .report = std::move(report)};
}

}

ipm::Outcome outcome_of(ipm::Form &form,
                        ipm::Problem &problem,
                        nlp::Referee &referee,
                        stopping::Policy &policy,
                        const Root &root,
                        const Method &method,
                        const Deadline &deadline,
                        Timing timing)
{
    if (std::optional<ipm::Outcome> judged =
            judge(root.model, form, problem, referee, policy, deadline, timing))
    {
        return *std::move(judged);
    }
    return ipm::solve(form,
                      root.lifted.start,
                      method.registry,
                      method.lookup,
                      method.preset,
                      deadline,
                      timing,
                      &referee);
}

}
