#include "solver/claim.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/pinned.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver
{

namespace
{

bool provable(const Model &model) noexcept
{
    return model.n_callbacks() == 0 && model.n_complements() == 0;
}

Real no_bound(const Solved &solved) noexcept
{
    return solved.problem.sense() * kNoBound;
}

std::vector<relax::Sides> sides_of(relax::Prover &prover, std::span<const Real> multipliers)
{
    std::vector<relax::Sides> sides(multipliers.size());
    for (std::size_t i = 0; i < multipliers.size(); ++i)
    {
        if (!is_zero(multipliers[i]))
        {
            sides[i] = prover.sides(to_index(i));
        }
    }
    return sides;
}

Real bound_of(const Solved &solved, relax::Prover &prover, const Lookup &lookup, Timing timing)
{
    const ipm::Bounds box = solved.problem.variable_bounds();
    const bool alone = single(box);
    if (!alone && !prover.objective())
    {
        return no_bound(solved);
    }
    const std::vector<Real> &rows = solved.point.rows;
    const std::vector<relax::Sides> sides =
        alone ? std::vector<relax::Sides>(rows.size()) : sides_of(prover, rows);
    const nlp::Proved proved{.objective = true, .rows = sides};
    nlp::Bound bound(solved.problem, solved.model, lookup, proved, nlp::Region::Exact);
    const nlp::Bound::Node node{.box = box, .x = solved.point.x, .rows = solved.point.rows};
    const nlp::Estimate estimate = bound.estimate(node, timing);
    return estimate.proved ? estimate.value : no_bound(solved);
}

bool provably_met(const Solved &solved, const Tolerances &tolerances, Timing timing)
{
    const ipm::Bounds box = solved.problem.variable_bounds();
    return !single(box) || standing_of(solved.problem, box, solved.model, tolerances, timing).met;
}

void set_ray(Point &point, nlp::Problem &problem, const Miss &miss)
{
    std::ranges::fill(point.rows, 0.0);
    point.rows[miss.row] = miss.weight;
    nlp::Lagrangian lagrangian(problem);
    const nlp::Weights weights{.objective = 0.0, .rows = point.rows};
    std::ranges::copy(lagrangian.weighted(point.x, weights), point.bounds.begin());
}

}

bool refutable(const Model &model, const ipm::Bounds &box)
{
    return provable(model) && single(box);
}

void certify(stopping::Report &report,
             Point &point,
             const Model &model,
             nlp::Problem &problem,
             const ipm::Bounds &box,
             const Lookup &lookup,
             Timing timing)
{
    if (report.status != TerminationStatus::LocallyInfeasible || !refutable(model, box))
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "certify");
    const Tolerances tolerances(lookup);
    const std::optional<Miss> miss = standing_of(problem, box, model, tolerances, timing).miss;
    if (miss)
    {
        set_ray(point, problem, *miss);
        stopping::refute(report, miss->support, tolerances);
    }
}

Real claim(stopping::Report &report,
           const Solved &solved,
           const Registry &registry,
           const Lookup &lookup,
           const Deadline &deadline,
           Timing timing)
{
    if (!stopping::converged(report) || !provable(solved.model))
    {
        return no_bound(solved);
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "claim");
    relax::Prover prover(solved.model, registry, lookup, timing, &deadline);
    const Real bound = bound_of(solved, prover, lookup, timing);
    const Tolerances tolerances(lookup);
    if (provably_met(solved, tolerances, timing))
    {
        stopping::prove(report, solved.objective, bound, solved.problem.sense(), tolerances);
    }
    return bound;
}

}
