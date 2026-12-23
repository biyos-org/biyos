#include "explorers.hpp"

#include "core/numeric/limits.hpp"

#include <cstddef>
#include <utility>

namespace biyos::test
{

using tree::Box;
using tree::Branch;
using tree::Candidate;
using tree::Change;
using tree::Evaluation;
using tree::Node;
using tree::Outcome;
using tree::Side;

Evaluation bounded(Real bound, std::optional<Candidate> candidate)
{
    return {.outcome = Outcome::Bounded, .bound = bound, .proved = true, .candidate = candidate};
}

Evaluation estimated(Real bound, std::optional<Candidate> candidate)
{
    return {.outcome = Outcome::Bounded, .bound = bound, .proved = false, .candidate = candidate};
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
            .candidate = candidate};
}

std::span<const Branch> Fork::split(Index column, Real upper, Real lower)
{
    changes_ = {Change{.column = column, .side = Side::Upper, .value = upper},
                Change{.column = column, .side = Side::Lower, .value = lower}};
    branches_ = {Branch{.changes = std::span(&changes_[0], 1), .estimate = 0.0},
                 Branch{.changes = std::span(&changes_[1], 1), .estimate = 0.0}};
    return branches_;
}

Scripted::Scripted(std::vector<Step> steps) : steps_(std::move(steps)) {}

Evaluation Scripted::evaluate(const Node &node, const Box &)
{
    return steps_.at(node.id).evaluation;
}

std::span<const Branch> Scripted::split(const Node &node, const Box &)
{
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

Halving::Halving(Index depth, Real growth) : depth_(depth), growth_(growth) {}

Evaluation Halving::evaluate(const Node &node, const Box &)
{
    return bounded(growth_ * static_cast<Real>(node.depth));
}

std::span<const Branch> Halving::split(const Node &node, const Box &)
{
    if (node.depth == depth_)
    {
        return {};
    }
    return fork_.split(node.depth, 2.0, 2.0);
}

}
