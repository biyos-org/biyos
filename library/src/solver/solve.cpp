#include "solver/solve.hpp"

#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/text.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "model/utils/checks.hpp"
#include "model/utils/linear.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/problem.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/refuse.hpp"
#include "solver/result.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::solver
{

namespace
{

using stopping::check_of;
using stopping::Report;
using stopping::Verdict;

constexpr std::string_view kConflict =
    " conflicts with its bounds, so the solve runs without presolve";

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
    if (stopping::detection_of(report) != nullptr)
    {
        return ResultStatus::Certificate;
    }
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

std::string record_of(const Model &model, const presolve::Conflict &conflict)
{
    const std::string_view noun = noun_of(conflict.family);
    const std::string *name = model.name_of(conflict.family, conflict.index);
    if (name == nullptr)
    {
        return item(noun, conflict.index);
    }
    return std::string(noun) + " '" + *name + "'";
}

void describe(Event &event, const Model &model, const presolve::Conflict &conflict)
{
    event.module = kSolver.text();
    event.text = record_of(model, conflict) + std::string(kConflict);
    event.fields.push_back(Field{.name = "family", .value = std::string(noun_of(conflict.family))});
    event.fields.push_back(Field{.name = "index", .value = text_of(conflict.index)});
}

void warn(Stream stream, const Model &model, const presolve::Conflict &conflict) noexcept
{
    const auto fill = [&](Event &event) { describe(event, model, conflict); };
    stream.emit(EventKind::Message, EventLevel::Warning, fill);
}

presolve::Reduction reduce(const Model &model, presolve::Engine &engine, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "presolve");
    presolve::Reduction reduction = engine.reduce(model, timing);
    if (reduction.conflict)
    {
        warn(timing.stream, model, *reduction.conflict);
        reduction.matrix.restore(model);
        reduction.steps.clear();
    }
    return reduction;
}

Real settle(nlp::Problem &problem, Point &point, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "settle");
    nlp::clamp_into(problem.variable_bounds(), point.x);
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
    presolve::Engine engine(env.registry(), lookup);
    const presolve::Reduction reduction = reduce(session.model(), engine, timing);
    nlp::Presolved presolved(problem, reduction, engine);
    ipm::Form form = ipm::Form::build(presolved, lookup, timing);
    nlp::Referee referee(form,
                         {.presolved = presolved, .reduction = reduction, .engine = engine},
                         problem,
                         lookup,
                         stopping::Policy(env.registry(), lookup, preset),
                         timing);
    const ipm::Outcome outcome =
        ipm::solve(form, start, env.registry(), lookup, preset, deadline, timing, &referee);
    Point point = referee.recover(outcome.iterate);
    const Report verified = referee.verify(point);
    const Real objective = settle(problem, point, timing);
    return result_of(std::move(point), objective, verified, outcome.report);
}

}
