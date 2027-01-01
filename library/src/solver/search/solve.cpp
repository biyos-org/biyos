#include "solver/search/solve.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/global.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "solver/claim.hpp"
#include "solver/fit.hpp"
#include "solver/method.hpp"
#include "solver/nlp/verify.hpp"
#include "solver/ranges.hpp"
#include "solver/result.hpp"
#include "solver/root.hpp"
#include "solver/search/explorer.hpp"
#include "solver/search/node.hpp"
#include "tree/search.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace biyos::solver::search
{

namespace
{

constexpr Real kAbsent = std::numeric_limits<Real>::quiet_NaN();

struct Choice
{
    const stopping::Report &report;
    const stopping::Incumbent &incumbent;
    const Point &point;
};

stopping::Tree undecided() noexcept
{
    return {.incumbent = std::nullopt,
            .bound = -kInfinity,
            .proven = -kInfinity,
            .nodes = 0,
            .open = 0,
            .undecided = true};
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

Result result_of(const stopping::Report &report, const stopping::Tree &tree, const Root &root)
{
    const Real sense = root.problem.sense();
    return {.termination = report.status,
            .primal = ResultStatus::None,
            .dual = ResultStatus::None,
            .claim = report.claim,
            .objective = kAbsent,
            .bound = sense * tree.proven,
            .nodes = tree.nodes,
            .point = absent(root.model),
            .report = report};
}

void take(Result &result, const Root &root, const stopping::Incumbent &found, const Point &best)
{
    result.primal = ResultStatus::Feasible;
    result.dual = dual_of(found.claim);
    result.objective = root.problem.sense() * found.objective;
    result.point = best;
    nlp::cut(result.point, root.lifted.prefix);
}

void restrain(Result &result, Claim found, Claim warrant) noexcept
{
    if (warrant == Claim::Global)
    {
        return;
    }
    stopping::restrain(result.report, (std::min)(found, warrant));
    result.termination = result.report.status;
    result.claim = result.report.claim;
}

Result answer_of(const Choice &choice,
                 const stopping::Tree &tree,
                 const Root &root,
                 const Tolerances &tolerances,
                 Timing timing)
{
    Result result = result_of(choice.report, tree, root);
    take(result, root, choice.incumbent, choice.point);
    const std::vector<Real> &x = result.point.x;
    const Claim warrant = warrant_of(root.problem, root.model, x, tolerances, timing);
    restrain(result, choice.incumbent.claim, warrant);
    return result;
}

}

Result solve(const Root &root, const Method &method, const Deadline &deadline, Timing timing)
{
    if (crossed(root.problem.variable_bounds()))
    {
        return result_of({}, undecided(), root);
    }
    const Registry &registry = method.registry;
    const Lookup &lookup = method.lookup;
    Proofs proofs = proofs_of(root.model, registry, lookup, timing, deadline);
    NodeSolve node(root, method, std::move(proofs), timing);
    Explorer explorer(node, registry, lookup, deadline, timing);
    tree::Search search(registry, lookup, node.box());
    const tree::Result searched = search.run(explorer, deadline, timing);
    const stopping::Tree &tree = searched.tree;
    if (!tree.incumbent)
    {
        return result_of(searched.report, tree, root);
    }
    const Tolerances tolerances(lookup);
    const Choice lowest{.report = searched.report,
                        .incumbent = *tree.incumbent,
                        .point = explorer.best()};
    Result result = answer_of(lowest, tree, root, tolerances, timing);
    if (searched.claimed)
    {
        const tree::Ending &ending = *searched.claimed;
        const Choice passed{.report = ending.report,
                            .incumbent = ending.incumbent,
                            .point = explorer.claimed()};
        Result converged = answer_of(passed, tree, root, tolerances, timing);
        if (converged.claim >= result.claim)
        {
            explorer.replace_incumbent();
            result = std::move(converged);
        }
    }
    result.fit = fit_of(root.problem, root.model, result.point.x, tolerances, timing);
    return result;
}

}
