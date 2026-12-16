#include "solver/solve.hpp"

#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/name.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "model/utils/linear.hpp"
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

using stopping::check_of;
using stopping::Report;
using stopping::Verdict;

constexpr StaticName kSolver = "solver";

struct Context
{
    const Registry &registry;
    const Lookup &lookup;
    Stopping preset;
    Timing timing;
};

ResultStatus status_of(Verdict verdict) noexcept
{
    switch (verdict)
    {
    case Verdict::Passed:
        return ResultStatus::Feasible;
    case Verdict::Failed:
        return ResultStatus::Infeasible;
    case Verdict::Skipped:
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
    if (stationarity == Verdict::Passed && complementarity == Verdict::Passed)
    {
        return ResultStatus::Feasible;
    }
    return ResultStatus::Unknown;
}

Result result_of(Point point, Real objective, const Report &verified, const Report &engine)
{
    Report report = stopping::merged(verified, engine);
    const ResultStatus primal = status_of(check_of(report, stopping::kFeasibility).verdict);
    const ResultStatus dual = dual_of(report);
    return {.termination = report.status,
            .primal = primal,
            .dual = dual,
            .claim = report.claim,
            .objective = objective,
            .point = std::move(point),
            .report = std::move(report)};
}

Stopping preset_of(const Model &model, const Lookup &lookup)
{
    const Stopping chosen = lookup.get_enum<Stopping>(Option::Stopping);
    switch (chosen)
    {
    case Stopping::Auto:
        return linear(model) ? Stopping::Gap : Stopping::Kkt;
    case Stopping::Kkt:
    case Stopping::Gap:
        return chosen;
    }
    return chosen;
}

void check(const Model &model, std::span<const Real> start, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "check");
    nlp::check_model(model);
    nlp::check_start(model, start);
}

nlp::Problem adapt(Session &session, const Lookup &lookup, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "problem");
    return nlp::Problem(session.model(), session.evaluation(), lookup);
}

Point recover(const ipm::Form &form,
              nlp::Problem &problem,
              const ipm::Iterate &iterate,
              Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "point");
    return nlp::Expansion(form, problem).point_of(iterate);
}

Report verify(nlp::Problem &problem, const Point &point, const Context &context)
{
    const Timer timer(context.timing.stream, context.timing.tree, kSolver, "verify");
    stopping::Policy policy(context.registry, context.lookup, context.preset);
    return nlp::Recheck(problem).verify(point, policy, context.timing);
}

Real settle(const ipm::Form &form, nlp::Problem &problem, Point &point, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "settle");
    nlp::clamp_into(form.original().variables.box, point.x);
    return problem.sense() * problem.objective(point.x);
}

}

Result solve(Session &session)
{
    const std::vector<Real> start = nlp::starts_of(session.model(), Family::Variable);
    return solve(session, start);
}

Result solve(Session &session, std::span<const Real> start)
{
    TimingTree tree;
    const Timing timing{.stream = session.stream(), .tree = tree};
    const Timer timer(timing.stream, tree, kSolver, "solve");
    check(session.model(), start, timing);
    const Lookup options = session.lookup();
    const Stopping preset = preset_of(session.model(), options);
    const Lookup lookup = options.filled(stopping::fills_of(preset));
    const Env &env = session.env();
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    nlp::Problem problem = adapt(session, lookup, timing);
    ipm::Form form = ipm::Form::build(problem, lookup, timing);
    const ipm::Outcome outcome =
        ipm::solve(form, start, env.registry(), lookup, preset, deadline, timing, nullptr);
    Point point = recover(form, problem, outcome.iterate, timing);
    const Report verified = verify(problem, point, {env.registry(), lookup, preset, timing});
    const Real objective = settle(form, problem, point, timing);
    return result_of(std::move(point), objective, verified, outcome.report);
}

}
