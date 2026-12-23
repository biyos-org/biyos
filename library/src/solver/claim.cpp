#include "solver/claim.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <cstddef>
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
    if (!prover.objective())
    {
        return no_bound(solved);
    }
    const std::vector<relax::Sides> sides = sides_of(prover, solved.point.rows);
    const nlp::Proved proved{.objective = true, .rows = sides};
    nlp::Bound bound(solved.problem, solved.model, lookup, proved, nlp::Region::Exact);
    const nlp::Bound::Node node{.box = solved.problem.variable_bounds(),
                                .x = solved.point.x,
                                .rows = solved.point.rows};
    const nlp::Estimate estimate = bound.estimate(node, timing);
    return estimate.proved ? estimate.value : no_bound(solved);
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
    stopping::prove(report, solved.objective, bound, Tolerances(lookup));
    return bound;
}

}
