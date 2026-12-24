#include "solver/search/solve.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/method.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/explorer.hpp"
#include "solver/search/node.hpp"
#include "tree/search.hpp"

#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

namespace biyos::solver::search
{

namespace
{

constexpr Real kAbsent = std::numeric_limits<Real>::quiet_NaN();

bool crossed(ipm::Bounds bounds) noexcept
{
    for (std::size_t j = 0; j < bounds.lower.size(); ++j)
    {
        if (bounds.upper[j] < bounds.lower[j])
        {
            return true;
        }
    }
    return false;
}

tree::Result undecided() noexcept
{
    return {.report = {},
            .tree = {.incumbent = std::nullopt,
                     .bound = -kInfinity,
                     .proven = -kInfinity,
                     .nodes = 0,
                     .open = 0,
                     .undecided = true},
            .source = std::nullopt};
}

ResultStatus dual_of(Claim claim) noexcept
{
    switch (claim)
    {
    case Claim::Global:
    case Claim::Local:
        return ResultStatus::Feasible;
    case Claim::None:
        return ResultStatus::Unknown;
    }
    return ResultStatus::Unknown;
}

Point absent(const Model &model)
{
    const std::size_t variables = to_size(model.n_variables());
    const std::size_t constraints = to_size(model.n_constraints());
    return {.x = std::vector<Real>(variables, kAbsent),
            .rows = std::vector<Real>(constraints, kAbsent),
            .bounds = std::vector<Real>(variables, kAbsent)};
}

Result result_of(const tree::Result &searched, const Root &root)
{
    const Real sense = root.problem.sense();
    return {.termination = searched.report.status,
            .primal = ResultStatus::None,
            .dual = ResultStatus::None,
            .claim = searched.report.claim,
            .objective = kAbsent,
            .bound = sense * searched.tree.proven,
            .nodes = searched.tree.nodes,
            .point = absent(root.model),
            .report = searched.report};
}

void take(Result &result, const Root &root, const stopping::Incumbent &found, const Point &best)
{
    result.primal = ResultStatus::Feasible;
    result.dual = dual_of(found.claim);
    result.objective = root.problem.sense() * found.objective;
    result.point = best;
    nlp::cut(result.point, root.lifted.prefix);
}

}

Result solve(const Root &root, const Method &method, const Deadline &deadline, Timing timing)
{
    if (crossed(root.problem.variable_bounds()))
    {
        return result_of(undecided(), root);
    }
    const Registry &registry = method.registry;
    const Lookup &lookup = method.lookup;
    NodeSolve node(root, method, proofs_of(root.model, registry, lookup, timing, deadline));
    Explorer explorer(node, registry, lookup, deadline, timing);
    tree::Search search(registry, lookup, node.box());
    const tree::Result searched = search.run(explorer, deadline, timing);
    Result result = result_of(searched, root);
    if (searched.tree.incumbent)
    {
        take(result, root, *searched.tree.incumbent, explorer.best());
    }
    return result;
}

}
