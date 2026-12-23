#include "branch/fractional.hpp"

#include "branch/rule.hpp"
#include "core/numbers.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "tree/domain.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace biyos::branch
{

using tree::Branch;
using tree::Change;
using tree::Side;

namespace
{

struct Choice
{
    Index column;
    Fork fork;
};

std::optional<Choice> farthest(const Subject &subject, std::span<const Real> point)
{
    const std::span<const Real> lower = subject.box.lower();
    const std::span<const Real> upper = subject.box.upper();
    std::optional<Choice> best;
    Real distance = 0.0;
    for (Index column = 0; column < subject.model.n_variables(); ++column)
    {
        const std::size_t at = to_size(column);
        const Real value = (std::max)(lower[at], (std::min)(point[at], upper[at]));
        const VariableKind kind = subject.model.variable(column).kind;
        const std::optional<Fork> fork = fork_of(kind, value, subject.tolerances);
        if (!fork)
        {
            continue;
        }
        const Real gap = (std::min)(value - fork->below, fork->above - value);
        if (!best || gap > distance)
        {
            best = Choice{.column = column, .fork = *fork};
            distance = gap;
        }
    }
    return best;
}

std::optional<Choice> longest(const Subject &subject)
{
    const std::span<const Real> lower = subject.box.lower();
    const std::span<const Real> upper = subject.box.upper();
    std::optional<Choice> best;
    Real length = 0.0;
    for (Index column = 0; column < subject.model.n_variables(); ++column)
    {
        const std::size_t at = to_size(column);
        const VariableKind kind = subject.model.variable(column).kind;
        const std::optional<Fork> halves = halves_of(kind, lower[at], upper[at]);
        if (!halves)
        {
            continue;
        }
        if (!best || upper[at] - lower[at] > length)
        {
            best = Choice{.column = column, .fork = *halves};
            length = upper[at] - lower[at];
        }
    }
    return best;
}

}

Split Fractional::do_split(const Subject &subject)
{
    const std::optional<Choice> choice =
        subject.point ? farthest(subject, *subject.point) : longest(subject);
    if (!choice)
    {
        return {};
    }
    const Index column = choice->column;
    changes_ = {Change{.column = column, .side = Side::Upper, .value = choice->fork.below},
                Change{.column = column, .side = Side::Lower, .value = choice->fork.above}};
    const std::span<const Change> changes = changes_;
    const Real estimate = subject.node.estimate;
    branches_ = {Branch{.changes = changes.first(1), .estimate = estimate},
                 Branch{.changes = changes.last(1), .estimate = estimate}};
    return branches_;
}

}
