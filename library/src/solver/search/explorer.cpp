#include "solver/search/explorer.hpp"

#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "solver/result.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <optional>
#include <span>
#include <string>

namespace biyos::solver::search
{

Explorer::Explorer(NodeSolve &solve,
                   const Registry &registry,
                   const Lookup &lookup,
                   const Deadline &deadline,
                   Timing timing)
    : solve_(solve), rule_(registry.select<branch::BranchingRule>(lookup)), tolerances_(lookup),
      deadline_(deadline), timing_(timing)
{
}

tree::Evaluation Explorer::evaluate(const tree::Node &node, const tree::Box &box, Real)
{
    const NodeResult solved = solve_.solve(box, deadline_, timing_);
    evaluated_ = node.id;
    point_ = solved.point;
    tree::Evaluation evaluation = solved.evaluation;
    if (evaluation.outcome == tree::Outcome::Bounded)
    {
        evaluation.candidate = attempt();
    }
    return evaluation;
}

void Explorer::accept(const tree::Node &node)
{
    check(node);
    incumbent_.assign(found_.begin(), found_.end());
}

std::span<const tree::Branch> Explorer::split(const tree::Node &node,
                                              const tree::Box &box,
                                              const tree::Bounds &bounds)
{
    check(node);
    tree::Node merged = node;
    merged.bound = bounds.pruning;
    merged.proven = bounds.proven;
    const branch::Subject subject{.node = merged,
                                  .box = box,
                                  .point = point_,
                                  .model = solve_.model(),
                                  .tolerances = tolerances_};
    return rule_->split(subject, timing_);
}

std::optional<tree::Candidate> Explorer::attempt()
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, "round");
    const std::optional<tree::Candidate> found = solve_.round();
    if (found)
    {
        const std::span<const Real> x = solve_.settled();
        found_.assign(x.begin(), x.end());
    }
    return found;
}

std::span<const Real> Explorer::incumbent() const noexcept
{
    return incumbent_;
}

void Explorer::check(const tree::Node &node) const
{
    if (evaluated_ != node.id)
    {
        throw Error(ErrorKind::Internal,
                    std::string(kSolver.text()),
                    "tree node other than the one last evaluated");
    }
}

}
