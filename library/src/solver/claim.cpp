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
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/lp/ray.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/pinned.hpp"
#include "solver/ranges.hpp"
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

bool suspected(const stopping::Report &report) noexcept
{
    return report.status == TerminationStatus::Infeasible && report.claim != Claim::Global;
}

bool boundable(const stopping::Report &report) noexcept
{
    const bool detected = stopping::detection_of(report) != nullptr;
    const bool stopped = stopping::limit_of(report) != nullptr && !detected;
    return stopping::converged(report) || stopped;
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

nlp::Bound::Node node_of(const Solved &solved) noexcept
{
    return {.box = solved.problem.variable_bounds(),
            .x = solved.point.x,
            .rows = solved.point.rows};
}

void set_ray(Point &point, nlp::Problem &problem, std::span<const Real> rows)
{
    std::vector<Real> x = point.x;
    x.resize(to_size(problem.shape().variables));
    nlp::Lagrangian lagrangian(problem);
    const std::span<const Real> slopes = lagrangian.weighted(x, {.objective = 0.0, .rows = rows});
    std::ranges::copy(rows.first(point.rows.size()), point.rows.begin());
    std::ranges::copy(slopes.first(point.bounds.size()), point.bounds.begin());
}

bool refuted(const Solved &solved,
             relax::Prover &prover,
             linalg::LinearSolver &solver,
             const Lookup &lookup,
             const Deadline &deadline,
             Timing timing)
{
    const std::vector<relax::Sides> sides = sides_of(prover, solved.point.rows);
    const nlp::Proved proved{.objective = false, .rows = sides};
    nlp::Bound bound(solved.problem, solved.model, lookup, proved, nlp::Region::Accepted);
    nlp::Bound::Node node = node_of(solved);
    if (bound.infeasible(node, timing))
    {
        return true;
    }
    const std::optional<nlp::Openings> openings = bound.openings(node, timing);
    if (!openings)
    {
        return false;
    }
    const std::optional<std::vector<Real>> rows =
        lp::corrected(*openings, solver, Tolerances(lookup), deadline, timing);
    if (!rows)
    {
        return false;
    }
    node.rows = *rows;
    if (!bound.infeasible(node, timing))
    {
        return false;
    }
    set_ray(solved.point, solved.problem, *rows);
    return true;
}

Real bound_of(const Solved &solved, relax::Prover &prover, const Lookup &lookup, Timing timing)
{
    const bool alone = single(solved.problem.variable_bounds());
    if (!alone && !prover.objective())
    {
        return no_bound(solved);
    }
    const std::vector<Real> &rows = solved.point.rows;
    const std::vector<relax::Sides> sides =
        alone ? std::vector<relax::Sides>(rows.size()) : sides_of(prover, rows);
    const nlp::Proved proved{.objective = true, .rows = sides};
    nlp::Bound bound(solved.problem, solved.model, lookup, proved, nlp::Region::Exact);
    const nlp::Estimate estimate = bound.estimate(node_of(solved), timing);
    return estimate.proved ? estimate.value : no_bound(solved);
}

bool provably_met(const Solved &solved, const Tolerances &tolerances, Timing timing)
{
    const ipm::Bounds box = solved.problem.variable_bounds();
    return !single(box) || standing_of(solved.problem, box, solved.model, tolerances, timing).met;
}

Claim claim_of(Existence existence) noexcept
{
    switch (existence)
    {
    case Existence::Proved:
        return Claim::Global;
    case Existence::Unknown:
        return Claim::Local;
    case Existence::Refuted:
        return Claim::None;
    }
    return Claim::None;
}
}

bool refutable(const Model &model, const ipm::Bounds &box)
{
    return provable(model) && single(box);
}

Claim warrant_of(const nlp::Problem &problem,
                 const Model &model,
                 std::span<const Real> x,
                 const Tolerances &tolerances,
                 Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, "warrant");
    Ranges ranges(model);
    ranges.place({.lower = x, .upper = x, .own = {}}, tolerances);
    const std::vector<Existence> functions = ranges.existence();
    const auto [objective, rows] = problem.functions();
    const ipm::Bounds sides = problem.row_bounds();
    Existence least = objective ? functions[to_size(*objective)] : Existence::Proved;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Constraint row{.function = rows[i], .lower = sides.lower[i], .upper = sides.upper[i]};
        if (!is_free(row))
        {
            least = (std::min)(least, functions[to_size(row.function)]);
        }
    }
    return claim_of(least);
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
        std::vector<Real> rows(point.rows.size());
        rows[miss->row] = miss->weight;
        set_ray(point, problem, rows);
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
    const bool doubted = suspected(report);
    const bool open = boundable(report) && provable(solved.model);
    if (!doubted && !open)
    {
        return no_bound(solved);
    }
    const Timer timer(timing.stream, timing.tree, kSolver, "claim");
    relax::Prover prover(solved.model, registry, lookup, timing, &deadline);
    if (doubted)
    {
        const auto solver = registry.select<linalg::LinearSolver>(lookup);
        if (refuted(solved, prover, *solver, lookup, deadline, timing))
        {
            stopping::refute(report);
        }
        return no_bound(solved);
    }
    const Real bound = bound_of(solved, prover, lookup, timing);
    const Tolerances tolerances(lookup);
    if (provably_met(solved, tolerances, timing))
    {
        stopping::prove(report, solved.objective, bound, solved.problem.sense(), tolerances);
    }
    return bound;
}

}
