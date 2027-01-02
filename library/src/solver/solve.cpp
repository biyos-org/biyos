#include "solver/solve.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/global.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/outcome.hpp"
#include "ipm/pairs/pairs.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "model/utils/linear.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/notices.hpp"
#include "presolve/proof.hpp"
#include "presolve/reduction.hpp"
#include "propagate/fbbt.hpp"
#include "solver/claim.hpp"
#include "solver/judge.hpp"
#include "solver/method.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/point.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/nlp/refuse.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/solve.hpp"

#include <memory>
#include <optional>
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

Result result_of(Point point, Real objective, Real bound, Report report)
{
    const ResultStatus primal = status_of(check_of(report, stopping::kFeasibility).verdict);
    const ResultStatus dual = dual_of(report);
    return {.termination = report.status,
            .primal = primal,
            .dual = dual,
            .claim = report.claim,
            .objective = objective,
            .bound = bound,
            .point = std::move(point),
            .report = std::move(report)};
}

Stopping preset_of(const Model &model, const Lookup &lookup)
{
    const Stopping chosen = lookup.get_enum<Stopping>(Option::Stopping);
    if (chosen != Stopping::Auto)
    {
        return chosen;
    }
    if (discrete(model))
    {
        return Stopping::Kkt;
    }
    return linear(model) ? Stopping::Gap : Stopping::Auto;
}

void check(const Model &model, std::span<const Real> start, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "check");
    nlp::check_model(model);
    nlp::check_start(model, start);
}

mpcc::Lift lift(Session &session, const Lookup &lookup, std::span<const Real> start, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "lift");
    return mpcc::lift(session.model(), session.evaluation(), lookup, start);
}

nlp::Problem adapt(Session &session, const Lookup &lookup, const mpcc::Lift &lifted, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "problem");
    return nlp::Problem(session.model(), session.evaluation(), lookup, lifted);
}

bool empty_box(const Model &model, const Lookup &lookup, const Deadline &deadline, Timing timing)
{
    if (!lookup.get_bool(Option::PropTighten))
    {
        return false;
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "propagate");
    std::vector<Real> lower;
    std::vector<Real> upper;
    for (const Variable &variable : model.variables(0, model.n_variables()))
    {
        lower.push_back(variable.lower);
        upper.push_back(variable.upper);
    }
    const propagate::Fbbt fbbt(model, lookup);
    return fbbt.tighten({.lower = lower, .upper = upper}, timing, &deadline).empty;
}

presolve::Reduction reduce(const Model &model,
                           presolve::Engine &engine,
                           const Lookup &lookup,
                           Timing timing)
{
    const Timer timer(timing.stream, timing.tree, presolve::kModule, "reduce");
    presolve::Reduction reduction = engine.reduce(model, timing);
    if (!reduction.conflict)
    {
        return reduction;
    }
    if (presolve::proves(reduction.matrix, *reduction.conflict, Tolerances(lookup)))
    {
        presolve::inform(timing.stream, model, *reduction.conflict);
        return reduction;
    }
    presolve::warn(timing.stream, model, *reduction.conflict);
    reduction.matrix.restore(model);
    reduction.steps.clear();
    reduction.conflict.reset();
    return reduction;
}

Result refuted(nlp::Problem &problem, const mpcc::Lift &lifted)
{
    Point point{.x = lifted.start,
                .rows = std::vector<Real>(to_size(problem.shape().rows)),
                .bounds = std::vector<Real>(lifted.start.size())};
    nlp::clamp_into(problem.variable_bounds(), point.x);
    const Real objective = problem.sense() * problem.objective(point.x);
    nlp::cut(point, lifted.prefix);
    return {
        .termination = TerminationStatus::Infeasible,
        .primal = ResultStatus::Infeasible,
        .dual = ResultStatus::Unknown,
        .claim = Claim::Global,
        .objective = objective,
        .bound = problem.sense() * kInfinity,
        .point = std::move(point),
        .report = {.status = TerminationStatus::Infeasible, .claim = Claim::Global, .checks = {}}};
}

std::unique_ptr<ipm::Pairing> pairing_of(const Registry &registry,
                                         const Lookup &lookup,
                                         const mpcc::Lift &lifted)
{
    return lifted.pairs.empty() ? nullptr : registry.select<ipm::Pairing>(lookup);
}

ipm::Problem &treat(ipm::Pairing *pairing,
                    nlp::Problem &problem,
                    const mpcc::Lift &lifted,
                    const Lookup &lookup,
                    Timing timing)
{
    if (pairing == nullptr)
    {
        return problem;
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "pairs");
    return pairing->prepare(problem, lifted.pairs, Tolerances(lookup), timing);
}

class Appraiser final : public ipm::Exit
{
  public:
    Appraiser(const Root &root,
              const Method &method,
              nlp::Referee &referee,
              const Deadline &deadline,
              Timing timing)
        : root_(root), lookup_(method.lookup), referee_(referee),
          claimant_(root.model, method.registry, method.lookup, deadline, timing), timing_(timing)
    {
    }

    ipm::Ruling judge(const ipm::Iterate &iterate) override { return referee_.judge(iterate); }

    Claim appraise(const ipm::Outcome &outcome) override
    {
        const Timer timer(timing_.stream, timing_.tree, kSolver, "appraise");
        return appraised(outcome).result.claim;
    }

    bool refutes(const ipm::Iterate &iterate) override;

    std::optional<Real> share(const ipm::Iterate &point) override { return referee_.share(point); }

    Result result(const ipm::Outcome &outcome);

  private:
    struct Appraisal
    {
        Result result;
        std::optional<nlp::Excuse> excuse;
    };

    Appraisal appraised(const ipm::Outcome &outcome);

    const Root &root_;
    const Lookup &lookup_;
    nlp::Referee &referee_;
    Claimant claimant_;
    Timing timing_;
};

bool Appraiser::refutes(const ipm::Iterate &iterate)
{
    Point point = referee_.witness(iterate);
    nlp::cut(point, root_.lifted.prefix);
    return claimant_.refutes({.problem = root_.problem, .point = point, .objective = 0.0});
}

Result Appraiser::result(const ipm::Outcome &outcome)
{
    Appraisal appraisal = appraised(outcome);
    if (appraisal.excuse)
    {
        referee_.note(*appraisal.excuse, EventLevel::Warning);
    }
    return std::move(appraisal.result);
}

Appraiser::Appraisal Appraiser::appraised(const ipm::Outcome &outcome)
{
    nlp::Problem &problem = root_.problem;
    Report report = outcome.report;
    Point point = referee_.recover(outcome);
    certify(report, point, root_.model, problem, problem.variable_bounds(), lookup_, timing_);
    const nlp::Verified verified = referee_.verify(point, outcome.misses);
    const Real objective = problem.sense() * referee_.settle(point, verified.report);
    nlp::cut(point, root_.lifted.prefix);
    report = stopping::merged(verified.report, report);
    const Solved solved{.problem = problem, .point = point, .objective = objective};
    const Real bound = claimant_.claim(report, solved);
    if (stopping::converged(report))
    {
        const Tolerances tolerances(lookup_);
        const Claim warrant = warrant_of(problem, root_.model, point.x, tolerances, timing_);
        stopping::restrain(report, warrant);
    }
    return {.result = result_of(std::move(point), objective, bound, std::move(report)),
            .excuse = verified.excuse};
}

Result continuous(const Root &root, const Method &method, const Deadline &deadline, Timing timing)
{
    const Registry &registry = method.registry;
    const Lookup &lookup = method.lookup;
    const mpcc::Lift &lifted = root.lifted;
    nlp::Problem &problem = root.problem;
    ipm::Form form = ipm::Form::build(root.postsolve.presolved, lookup, timing);
    nlp::Policies policies = nlp::policies_of(registry, lookup, method.preset, lifted);
    nlp::Referee referee(form,
                         root.postsolve,
                         problem,
                         recheck_of(root, problem, lookup),
                         lookup,
                         policies,
                         timing);
    Appraiser appraiser(root, method, referee, deadline, timing);
    const Attempt attempt{.form = form,
                          .problem = problem,
                          .referee = referee,
                          .exit = appraiser,
                          .policy = policies.accept};
    ipm::Outcome outcome = outcome_of(attempt, root, method, deadline, timing);
    return appraiser.result(retried(attempt, root, method, std::move(outcome), deadline, timing));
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
    const mpcc::Lift lifted = lift(session, lookup, start, timing);
    nlp::Problem problem = adapt(session, lookup, lifted, timing);
    if (empty_box(session.model(), lookup, deadline, timing))
    {
        return refuted(problem, lifted);
    }
    const std::unique_ptr<ipm::Pairing> pairing = pairing_of(env.registry(), lookup, lifted);
    ipm::Problem &treated = treat(pairing.get(), problem, lifted, lookup, timing);
    presolve::Engine engine(env.registry(), lookup);
    const presolve::Reduction reduction = reduce(session.model(), engine, lookup, timing);
    if (reduction.conflict)
    {
        return refuted(problem, lifted);
    }
    nlp::Presolved presolved(treated, reduction, engine);
    const mpcc::Measure measure(session.model(), session.evaluation(), lookup, lifted);
    const Root root{.model = session.model(),
                    .evaluation = session.evaluation(),
                    .problem = problem,
                    .postsolve = {.presolved = presolved, .reduction = reduction, .engine = engine},
                    .measure = measure,
                    .lifted = lifted};
    const Method method{.registry = env.registry(), .lookup = lookup, .preset = preset};
    return discrete(session.model()) ? search::solve(root, method, deadline, timing)
                                     : continuous(root, method, deadline, timing);
}

}
