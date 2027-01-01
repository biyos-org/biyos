#include "rig.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "mixed.hpp"
#include "model/session/session.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "solver/bricks.hpp"
#include "solver/method.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/node.hpp"
#include "solver/solve.hpp"
#include "tree/domain.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace biyos::test
{

namespace
{

using solver::search::NodeSolve;

Lookup configured(Env &env, const Setup &setup)
{
    solver::add_bricks(env.registry(), env.pool());
    env.options().set_bool(Option::Presolve, setup.presolve);
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    if (setup.limit)
    {
        env.options().set_int(Option::IterationLimit, *setup.limit);
    }
    if (setup.time)
    {
        env.options().set_double(Option::TimeLimit, *setup.time);
    }
    if (setup.feasibility)
    {
        env.options().set_double(Option::FeasAbs, setup.feasibility->absolute);
        env.options().set_double(Option::FeasRel, setup.feasibility->relative);
    }
    return Lookup(env.options()).filled(stopping::fills_of(Stopping::Kkt));
}

presolve::Reduction reduced(const Model &model, presolve::Engine &engine, Timing timing)
{
    presolve::Reduction reduction = engine.reduce(model, timing);
    if (reduction.conflict)
    {
        reduction.matrix.restore(model);
        reduction.steps.clear();
    }
    return reduction;
}

NodeSolve solver_of(Rig &rig)
{
    const solver::Root root{
        .model = rig.model,
        .evaluation = rig.evaluation,
        .problem = rig.problem,
        .postsolve = {.presolved = rig.presolved, .reduction = rig.reduction, .engine = rig.engine},
        .measure = rig.measure,
        .lifted = rig.lift};
    const solver::Method method{.registry = rig.env.registry(),
                                .lookup = rig.lookup,
                                .preset = Stopping::Kkt};
    return {root,
            method,
            solver::search::proofs_of(rig.model,
                                      rig.env.registry(),
                                      rig.lookup,
                                      rig.timing,
                                      rig.deadline),
            rig.timing};
}

}

Rig::Rig(Model built, const Setup &setup)
    : lookup(configured(env, setup)), model(std::move(built)),
      start(solver::nlp::starts_of(model, Family::Variable)),
      lift(solver::mpcc::lift(model, evaluation, lookup, start)),
      problem(model, evaluation, lookup, lift), measure(model, evaluation, lookup, lift),
      reduction(reduced(model, engine, timing)), node(solver_of(*this))
{
}

solver::search::NodeResult Rig::solve(std::span<const Real> lower, std::span<const Real> upper)
{
    return node.solve(tree::Box(lower, upper), deadline, timing);
}

solver::Result Rig::relaxation(std::span<const Real> lower, std::span<const Real> upper)
{
    Session session(env);
    session.change() = relaxed(model, lower, upper);
    return solver::solve(session);
}

Real Rig::dual(const solver::Result &relaxed,
               std::span<const Real> lower,
               std::span<const Real> upper)
{
    const solver::search::Proofs proofs =
        solver::search::proofs_of(model, env.registry(), lookup, timing, deadline);
    solver::nlp::Bound bound(problem,
                             model,
                             lookup,
                             {.objective = proofs.objective, .rows = proofs.rows},
                             solver::nlp::Region::Accepted);
    const ipm::Bounds box{.lower = lower, .upper = upper, .own = problem.variable_bounds().own};
    const solver::nlp::Bound::Node at{.box = box, .x = relaxed.point.x, .rows = relaxed.point.rows};
    return problem.sense() * bound.estimate(at, timing).value;
}

Real Rig::noise(Real value) const
{
    const Real scale = (std::max)(1.0, std::abs(value));
    return stopping::threshold_of(scale, tolerances.gap());
}

}
