#include "explorers.hpp"

#include "core/numeric/limits.hpp"

#include <cstddef>
#include <utility>

namespace biyos::test
{

using tree::Bounds;
using tree::Box;
using tree::Branch;
using tree::Candidate;
using tree::Change;
using tree::Depths;
using tree::Evaluation;
using tree::Node;
using tree::Outcome;
using tree::Side;

Evaluation bounded(Real bound, std::optional<Candidate> candidate)
{
    return {.outcome = Outcome::Bounded,
            .bound = bound,
            .proved = true,
            .candidate = candidate,
            .claimed = passing(candidate)};
}

Evaluation estimated(Real bound, std::optional<Candidate> candidate)
{
    return {.outcome = Outcome::Bounded,
            .bound = bound,
            .proved = false,
            .candidate = candidate,
            .claimed = passing(candidate)};
}

Evaluation infeasible(bool proved)
{
    return {.outcome = Outcome::Infeasible,
            .bound = 0.0,
            .proved = proved,
            .candidate = std::nullopt};
}

Evaluation unresolved(std::optional<Candidate> candidate)
{
    return {.outcome = Outcome::Unresolved,
            .bound = kInfinity,
            .proved = true,
            .candidate = candidate,
            .claimed = passing(candidate)};
}

Evaluation exact(Evaluation evaluation, Real bound)
{
    evaluation.exact = bound;
    return evaluation;
}

Evaluation claimed(Evaluation evaluation, Real objective)
{
    evaluation.claimed = Candidate{.objective = objective, .converged = true};
    return evaluation;
}

std::optional<Candidate> passing(std::optional<Candidate> candidate)
{
    return candidate && candidate->converged ? candidate : std::nullopt;
}

std::span<const Branch> Fork::split(Index column, Real upper, Real lower)
{
    changes_ = {Change{.column = column, .side = Side::Upper, .value = upper},
                Change{.column = column, .side = Side::Lower, .value = lower}};
    branches_ = {Branch{.changes = std::span(&changes_[0], 1), .estimate = 0.0},
                 Branch{.changes = std::span(&changes_[1], 1), .estimate = 0.0}};
    return branches_;
}

Scripted::Scripted(std::vector<Step> steps, Depths depths)
    : steps_(std::move(steps)), depths_(depths)
{
}

Depths Scripted::depths(const Box &) const
{
    return depths_;
}

Evaluation Scripted::evaluate(const Node &node, const Box &, Real incumbent)
{
    seen_.visited.push_back(node.id);
    seen_.incumbents.push_back(incumbent);
    return steps_.at(node.id).evaluation;
}

void Scripted::accept(const Node &node)
{
    seen_.accepted.push_back(node.id);
}

void Scripted::hold(const Node &node)
{
    seen_.held.push_back(node.id);
}

std::span<const Branch> Scripted::split(const Node &node, const Box &, const Bounds &bounds)
{
    seen_.bounds.push_back(bounds);
    const Index count = steps_.at(node.id).children;
    for (Index k = 0; k < count; ++k)
    {
        const std::size_t at = to_size(k);
        changes_[at] = {.column = node.depth,
                        .side = Side::Upper,
                        .value = 5.0 - static_cast<Real>(k)};
        branches_[at] = {.changes = std::span(&changes_[at], 1),
                         .estimate = 7.0 + static_cast<Real>(k)};
    }
    return std::span(branches_).first(to_size(count));
}

const Seen &Scripted::seen() const noexcept
{
    return seen_;
}

Halving::Halving(Index depth, Real growth, std::optional<Candidate> leaf)
    : depth_(depth), growth_(growth), leaf_(leaf)
{
}

Depths Halving::depths(const Box &) const
{
    return {.choices = depth_, .reach = depth_};
}

Evaluation Halving::evaluate(const Node &node, const Box &, Real)
{
    const Real bound = growth_ * static_cast<Real>(node.id);
    return bounded(bound, node.depth == depth_ ? leaf_ : std::nullopt);
}

void Halving::accept(const Node &) {}

void Halving::hold(const Node &) {}

std::span<const Branch> Halving::split(const Node &node, const Box &, const Bounds &)
{
    if (node.depth == depth_)
    {
        return {};
    }
    return fork_.split(node.depth, 2.0, 2.0);
}

}
