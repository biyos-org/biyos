#include "solver/search/explorer.hpp"

#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "solver/result.hpp"
#include "solver/search/candidate.hpp"
#include "solver/search/node.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace biyos::solver::search
{

namespace
{

constexpr StaticName kRound = "round";
constexpr StaticName kFix = "fix";

void reserve(Point &point, const Model &model)
{
    const std::size_t columns = to_size(model.n_variables());
    point.x.reserve(columns);
    point.rows.reserve(to_size(model.n_constraints()));
    point.bounds.reserve(columns);
}

bool beats(const tree::Candidate &one, const std::optional<tree::Candidate> &held) noexcept
{
    return !held || better(one, *held);
}

void describe(Event &event, std::string_view brick, Real objective)
{
    event.module = kSolver.text();
    event.fields = {{"objective", text_of(objective)},
                    {"brick", std::string(brick)},
                    {"rank", "1"}};
}

struct Trade
{
    Real objective;
    Real best;
    Real allowed;
};

void describe(Event &event, const Trade &trade)
{
    event.module = kSolver.text();
    event.text = "a better point within the gap tolerance fails the convergence tests";
    event.fields = {{"objective", text_of(trade.objective)},
                    {"best", text_of(trade.best)},
                    {"tol", text_of(trade.allowed)}};
}

}

Explorer::Explorer(NodeSolve &solve,
                   const Registry &registry,
                   const Lookup &lookup,
                   const Deadline &deadline,
                   Timing timing)
    : solve_(solve), rule_(registry.select<branch::BranchingRule>(lookup)), tolerances_(lookup),
      gap_(lookup), deadline_(deadline), timing_(timing)
{
    const std::size_t columns = to_size(solve.model().n_variables());
    point_.reserve(columns);
    pins_.lower.reserve(columns);
    pins_.upper.reserve(columns);
    for (Point *point : {&found_.point, &passed_.point, &best_.point, &held_.point})
    {
        reserve(*point, solve.model());
    }
}

tree::Depths Explorer::depths(const tree::Box &box) const
{
    const Choices choices = choices_of(solve_.model(), box.lower(), box.upper());
    return {.choices = choices.open, .reach = choices.levels};
}

tree::Evaluation Explorer::evaluate(const tree::Node &node, const tree::Box &box, Real incumbent)
{
    const NodeResult solved = solve_.solve(box, deadline_, timing_);
    evaluated_ = node.id;
    pointed_ = solved.point.has_value();
    value_ = solved.converged ? solved.objective : node.estimate;
    tree::Evaluation evaluation = solved.evaluation;
    if (pointed_)
    {
        point_.assign(solved.point->begin(), solved.point->end());
    }
    if (!proved(tree::merged(node, evaluation).proven, incumbent))
    {
        evaluation.exact = (std::max)(evaluation.exact, solve_.exact(timing_));
    }
    if (evaluation.outcome == tree::Outcome::Bounded)
    {
        attempt(node, box, evaluation);
    }
    const Real candidate = evaluation.candidate ? evaluation.candidate->objective : kInfinity;
    leaf_ = closed(node, solved, candidate, incumbent);
    return evaluation;
}

void Explorer::accept(const tree::Node &node)
{
    check(node);
    best_ = found_;
    announce(best_);
}

void Explorer::hold(const tree::Node &node)
{
    check(node);
    held_ = passed_;
}

void Explorer::replace_incumbent()
{
    const Real sense = solve_.sense();
    const Trade trade{.objective = sense * held_.objective,
                      .best = sense * best_.objective,
                      .allowed = gap_.allowance(held_.objective)};
    const auto fill = [&](Event &event) { describe(event, trade); };
    timing_.stream.emit(EventKind::Message, EventLevel::Info, fill);
    best_ = held_;
    announce(best_);
}

std::span<const tree::Branch> Explorer::split(const tree::Node &node,
                                              const tree::Box &box,
                                              const tree::Bounds &bounds)
{
    check(node);
    if (leaf_)
    {
        return {};
    }
    tree::Node merged = node;
    merged.bound = bounds.pruning;
    merged.proven = bounds.proven;
    merged.estimate = value_;
    const branch::Subject subject{.node = merged,
                                  .box = box,
                                  .point = point(),
                                  .model = solve_.model(),
                                  .tolerances = tolerances_};
    return rule_->split(subject, timing_);
}

bool Explorer::proved(Real proven, Real incumbent) const noexcept
{
    return !(proven < kInfinity) || gap_.closes(incumbent, proven);
}

bool Explorer::closed(const tree::Node &node,
                      const NodeResult &solved,
                      Real candidate,
                      Real incumbent) const
{
    if (!solved.converged)
    {
        return false;
    }
    const Real value = solved.objective;
    if (gap_.closes(candidate, value) && integral(solve_.model(), tolerances_, point_))
    {
        return true;
    }
    const bool still = gap_.closes(value, node.estimate) && gap_.closes(node.estimate, value);
    return still && gap_.closes((std::min)(candidate, incumbent), value);
}

void Explorer::attempt(const tree::Node &node, const tree::Box &box, tree::Evaluation &evaluation)
{
    const Timer timer(timing_.stream, timing_.tree, kSolver, kRound);
    weigh(kRound.text(), solve_.round(), evaluation);
    const bool settled = evaluation.claimed.has_value();
    if (node.depth > 0 && (settled || !integral(solve_.model(), tolerances_, point_)))
    {
        return;
    }
    weigh(kFix.text(), repair(box), evaluation);
}

void Explorer::weigh(std::string_view brick,
                     const std::optional<tree::Candidate> &candidate,
                     tree::Evaluation &evaluation)
{
    if (!candidate)
    {
        return;
    }
    if (beats(*candidate, evaluation.candidate))
    {
        evaluation.candidate = candidate;
        keep(found_, brick, candidate->objective);
    }
    if (candidate->converged && beats(*candidate, evaluation.claimed))
    {
        evaluation.claimed = candidate;
        keep(passed_, brick, candidate->objective);
    }
}

void Explorer::keep(Found &found, std::string_view brick, Real objective) const
{
    found.brick = brick;
    found.objective = objective;
    found.point = solve_.settled();
}

void Explorer::announce(const Found &found) const
{
    const Real objective = solve_.sense() * found.objective;
    const auto fill = [&](Event &event) { describe(event, found.brick, objective); };
    timing_.stream.emit(EventKind::Solution, EventLevel::Info, fill);
}

std::optional<tree::Candidate> Explorer::repair(const tree::Box &box)
{
    if (!pin(solve_.model(), tolerances_, box, point_, pins_))
    {
        return std::nullopt;
    }
    const Timer timer(timing_.stream, timing_.tree, kSolver, kFix);
    if (!solve_.fix(pins_.lower, pins_.upper, deadline_, timing_))
    {
        return std::nullopt;
    }
    return solve_.round();
}

std::optional<std::span<const Real>> Explorer::point() const noexcept
{
    if (!pointed_)
    {
        return std::nullopt;
    }
    return std::span<const Real>(point_);
}

std::span<const Real> Explorer::incumbent() const noexcept
{
    return best_.point.x;
}

const Point &Explorer::best() const noexcept
{
    return best_.point;
}

const Point &Explorer::claimed() const noexcept
{
    return held_.point;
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
