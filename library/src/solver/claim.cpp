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
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::solver
{

namespace
{

constexpr int kMoves = 8;
constexpr std::string_view kSparse = "multifrontal";

bool provable(const Model &model) noexcept
{
    return model.n_callbacks() == 0 && model.n_complements() == 0;
}

bool suspected(const stopping::Report &report) noexcept
{
    return report.status == TerminationStatus::Infeasible && report.claim != Claim::Global;
}

bool missed(const stopping::Report &report) noexcept
{
    return report.status == TerminationStatus::LocallyInfeasible;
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

std::optional<Real> ray_of(nlp::Bound &dual,
                           const nlp::Bound::Node &node,
                           const Solved &solved,
                           Timing timing)
{
    const std::optional<nlp::Refutation> found = dual.refutation(node, timing);
    if (!found)
    {
        return std::nullopt;
    }
    set_ray(solved.point, solved.problem, found->rows);
    return found->support;
}

struct Stage
{
    std::size_t held = 0;
    std::ptrdiff_t zeros = 0;
    Index open = 0;
};

Stage stage_of(const nlp::Openings &openings)
{
    return {.held = openings.columns.size(),
            .zeros = std::ranges::count_if(openings.rows, is_zero),
            .open = openings.open};
}

bool advances(const Stage &last, const Stage &next) noexcept
{
    return next.held > last.held || next.zeros > last.zeros || next.open < last.open;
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

Claimant::Claimant(const Model &model,
                   const Registry &registry,
                   const Lookup &lookup,
                   const Deadline &deadline,
                   Timing timing)
    : model_(model), registry_(registry), lookup_(lookup), deadline_(deadline), timing_(timing)
{
}

Real Claimant::claim(stopping::Report &report, const Solved &solved)
{
    const bool doubted = suspected(report);
    const bool missing = missed(report) && provable(model_);
    const bool open = boundable(report) && provable(model_);
    if (!doubted && !missing && !open)
    {
        return no_bound(solved);
    }
    const Timer timer(timing_.stream, timing_.tree, kSolver, "claim");
    if (doubted || missing)
    {
        refute(report, solved);
        return no_bound(solved);
    }
    bound(solved);
    if (provably_met(solved))
    {
        const Tolerances tolerances(lookup_);
        stopping::prove(report, solved.objective, *bound_, solved.problem.sense(), tolerances);
    }
    return *bound_;
}

bool Claimant::refutes(const Solved &solved)
{
    if (!provable(model_))
    {
        return false;
    }
    const Timer timer(timing_.stream, timing_.tree, kSolver, "claim");
    const std::optional<Real> support = refuted(solved);
    return support && stopping::refutes(*support, Tolerances(lookup_));
}

void Claimant::refute(stopping::Report &report, const Solved &solved)
{
    const std::optional<Real> support = refuted(solved);
    if (!support)
    {
        return;
    }
    if (missed(report))
    {
        stopping::refute(report, *support, Tolerances(lookup_));
        return;
    }
    stopping::refute(report);
}

void Claimant::raise(Real bound, Real sense) noexcept
{
    if (!bound_ || sense * bound > sense * *bound_)
    {
        bound_ = bound;
    }
}

relax::Prover &Claimant::prover()
{
    if (!prover_)
    {
        prover_.emplace(model_, registry_, lookup_, timing_, &deadline_);
    }
    return *prover_;
}

template <std::predicate<Real> Worth>
std::optional<nlp::Openings> Claimant::repaired(nlp::Bound &dual,
                                                nlp::Bound::Node node,
                                                Real objective,
                                                Worth worth)
{
    const Tolerances tolerances(lookup_);
    std::unique_ptr<linalg::LinearSolver> solver;
    std::vector<Real> rows;
    std::vector<nlp::Opening> held;
    Stage last;
    for (int move = 0;; ++move)
    {
        std::optional<nlp::Openings> openings = dual.openings(node, objective, held, timing_);
        if (!openings || openings->open == 0)
        {
            return openings;
        }
        const Stage stage = stage_of(*openings);
        const bool repeated = move > 0;
        if (move == kMoves || !advances(last, stage) || (repeated && !worth(openings->value)))
        {
            return std::nullopt;
        }
        if (!solver)
        {
            solver = registry_.make<linalg::LinearSolver>(kSparse, lookup_);
        }
        std::optional<std::vector<Real>> candidate =
            lp::corrected(*openings, *solver, tolerances, deadline_, timing_);
        if (!candidate)
        {
            return std::nullopt;
        }
        rows = std::move(*candidate);
        node.rows = rows;
        held = std::move(openings->columns);
        last = stage;
    }
}

std::optional<Real> Claimant::refuted(const Solved &solved)
{
    const std::vector<relax::Sides> sides = sides_of(prover(), solved.point.rows);
    const nlp::Proved proved{.objective = false, .rows = sides};
    nlp::Bound dual(solved.problem, model_, lookup_, proved, nlp::Region::Accepted);
    const nlp::Bound::Node node = node_of(solved);
    if (const std::optional<Real> support = ray_of(dual, node, solved, timing_))
    {
        return support;
    }
    const std::optional<nlp::Openings> closed = repaired(dual, node, 0.0, nlp::infeasible);
    if (!closed || !nlp::infeasible(closed->value))
    {
        return std::nullopt;
    }
    set_ray(solved.point, solved.problem, closed->rows);
    return closed->value;
}

void Claimant::bound(const Solved &solved)
{
    const Real sense = solved.problem.sense();
    raise(no_bound(solved), sense);
    const bool alone = single(solved.problem.variable_bounds());
    if (!alone && !prover().objective())
    {
        return;
    }
    const std::vector<Real> &rows = solved.point.rows;
    const std::vector<relax::Sides> sides =
        alone ? std::vector<relax::Sides>(rows.size()) : sides_of(prover(), rows);
    const nlp::Proved proved{.objective = true, .rows = sides};
    nlp::Bound dual(solved.problem, model_, lookup_, proved, nlp::Region::Exact);
    const nlp::Bound::Node node = node_of(solved);
    const nlp::Estimate estimate = dual.estimate(node, timing_);
    if (estimate.proved)
    {
        raise(estimate.value, sense);
    }
    const Tolerances tolerances(lookup_);
    const auto closes = [&](Real least)
    { return stopping::closes(solved.objective, sense * least, sense, tolerances); };
    if (closes(sense * *bound_))
    {
        return;
    }
    if (const std::optional<nlp::Openings> closed = repaired(dual, node, 1.0, closes))
    {
        raise(sense * closed->value, sense);
    }
}

bool Claimant::provably_met(const Solved &solved) const
{
    const ipm::Bounds box = solved.problem.variable_bounds();
    const Tolerances tolerances(lookup_);
    return !single(box) || standing_of(solved.problem, box, model_, tolerances, timing_).met;
}

}
