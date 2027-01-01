#include "branch/fractional.hpp"

#include "branch/rule.hpp"
#include "core/numbers.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "tree/domain.hpp"

#include <algorithm>
#include <cmath>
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
    bool upward;
};

std::optional<Real> value_at(const Subject &subject, std::size_t at) noexcept
{
    if (!subject.point)
    {
        return std::nullopt;
    }
    return (*subject.point)[at];
}

Real fraction_of(Real value, Box box) noexcept
{
    const Real held = clamped(value, box);
    return std::abs(held - std::round(held));
}

bool nearer_above(const Fork &fork, std::optional<Real> value) noexcept
{
    return value && fork.above - *value < *value - fork.below;
}

std::optional<Choice> chosen(const Subject &subject)
{
    const std::span<const Real> lower = subject.box.lower();
    const std::span<const Real> upper = subject.box.upper();
    std::optional<Choice> best;
    Real score = 0.0;
    for (Index column = 0; column < subject.model.n_variables(); ++column)
    {
        const std::size_t at = to_size(column);
        const Box box{.lower = lower[at], .upper = upper[at]};
        const std::optional<Real> value = value_at(subject, at);
        const VariableKind kind = subject.model.variable(column).kind;
        const std::optional<Fork> fork = fork_of(kind, box, value);
        if (!fork)
        {
            continue;
        }
        const Real gain = value ? fraction_of(*value, box) : box.upper - box.lower;
        if (!best || gain > score)
        {
            best = Choice{.column = column, .fork = *fork, .upward = nearer_above(*fork, value)};
            score = gain;
        }
    }
    return best;
}

}

Split Fractional::do_split(const Subject &subject)
{
    const std::optional<Choice> choice = chosen(subject);
    if (!choice)
    {
        return {};
    }
    const Index column = choice->column;
    changes_ = {Change{.column = column, .side = Side::Upper, .value = choice->fork.below},
                Change{.column = column, .side = Side::Lower, .value = choice->fork.above}};
    if (choice->upward)
    {
        std::ranges::reverse(changes_);
    }
    const std::span<const Change> changes = changes_;
    const Real estimate = subject.node.estimate;
    branches_ = {Branch{.changes = changes.first(1), .estimate = estimate},
                 Branch{.changes = changes.last(1), .estimate = estimate}};
    return branches_;
}

}
