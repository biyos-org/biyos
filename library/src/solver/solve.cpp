#include "solver/solve.hpp"

#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/name.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "model/session/session.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/refuse.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"

#include <span>
#include <utility>
#include <vector>

namespace biyos::solver
{

namespace
{

using stopping::Check;
using stopping::check_of;
using stopping::Kind;
using stopping::Report;
using stopping::Verdict;

constexpr StaticName kSolver = "solver";

struct Context
{
    const Registry &registry;
    const Lookup &lookup;
    Timing timing;
};

struct Verified
{
    Report report;
    Real objective;
};

ResultStatus status_of(Verdict verdict) noexcept
{
    switch (verdict)
    {
    case Verdict::Held:
        return ResultStatus::Feasible;
    case Verdict::Failed:
        return ResultStatus::Infeasible;
    case Verdict::Unchecked:
        return ResultStatus::Unknown;
    }
    return ResultStatus::Unknown;
}

ResultStatus dual_of(const Report &report)
{
    const Verdict stationarity = check_of(report, stopping::kStationarity).verdict;
    const Verdict complementarity = check_of(report, stopping::kComplementarity).verdict;
    if (stationarity == Verdict::Failed || complementarity == Verdict::Failed)
    {
        return ResultStatus::Infeasible;
    }
    if (stationarity == Verdict::Held && complementarity == Verdict::Held)
    {
        return ResultStatus::Feasible;
    }
    return ResultStatus::Unknown;
}

TerminationStatus termination_of(const Report &verified, const Report &engine) noexcept
{
    if (verified.claim == Claim::Local)
    {
        return TerminationStatus::LocallySolved;
    }
    if (engine.status == TerminationStatus::LocallySolved)
    {
        return TerminationStatus::NotSolved;
    }
    return engine.status;
}

Report merged(Report verified, const Report &engine)
{
    for (Check &check : verified.checks)
    {
        if (check.kind == Kind::Limit)
        {
            check = check_of(engine, check.name);
        }
    }
    verified.status = termination_of(verified, engine);
    return verified;
}

Result result_of(Point point, const Verified &verified, const Report &engine)
{
    const Report &report = verified.report;
    return {.termination = termination_of(report, engine),
            .primal = status_of(check_of(report, stopping::kFeasibility).verdict),
            .dual = dual_of(report),
            .claim = report.claim,
            .objective = verified.objective,
            .point = std::move(point),
            .report = merged(report, engine)};
}

nlp::Problem adapt(Session &session, const Lookup &lookup, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "problem");
    return nlp::Problem(session.model(), session.evaluation(), lookup);
}

Verified verify(nlp::Problem &problem, const Point &point, const Context &context)
{
    const Timer timer(context.timing.stream, context.timing.tree, kSolver, "verify");
    stopping::Policy policy(context.registry, context.lookup);
    return {.report = nlp::verify(problem, point, policy, context.timing),
            .objective = problem.sense() * problem.objective(point.x)};
}

}

Result solve(Session &session)
{
    const std::vector<Real> start(to_size(session.model().n_variables()), 0.0);
    return solve(session, start);
}

Result solve(Session &session, std::span<const Real> start)
{
    TimingTree tree;
    const Timing timing{.stream = session.stream(), .tree = tree};
    const Timer timer(timing.stream, tree, kSolver, "solve");
    nlp::check_model(session.model());
    nlp::check_start(session.model(), start);
    const Lookup lookup = session.lookup();
    const Env &env = session.env();
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    nlp::Problem problem = adapt(session, lookup, timing);
    ipm::Form form = ipm::Form::build(problem, lookup, timing);
    const ipm::Outcome outcome = ipm::solve(form, start, env.registry(), lookup, deadline, timing);
    Point point = nlp::point_of(form, problem, outcome.iterate);
    const Verified verified = verify(problem, point, {env.registry(), lookup, timing});
    return result_of(std::move(point), verified, outcome.report);
}

}
