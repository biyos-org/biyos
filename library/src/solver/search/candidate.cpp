#include "solver/search/candidate.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/form/problem.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "solver/nlp/referee.hpp"
#include "solver/result.hpp"
#include "tree/search.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::search
{

namespace
{

Real nearest(Real value) noexcept
{
    const Real below = std::floor(value);
    const Real above = std::ceil(value);
    return above - value < value - below ? above : below;
}

}

std::optional<Real> pin_of(VariableKind kind,
                           Real value,
                           Box node,
                           const Tolerances &tolerances) noexcept
{
    const Real target = (std::max)((std::min)(nearest(value), node.upper), node.lower);
    return integer_of(kind, target, tolerances);
}

bool inside(ipm::Bounds box, std::size_t column, Real value) noexcept
{
    return !(value < box.lower[column]) && !(box.upper[column] < value);
}

bool rounded(const Model &model,
             const Tolerances &tolerances,
             ipm::Bounds box,
             std::span<Real> x) noexcept
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const std::size_t column = to_size(j);
        const VariableKind kind = model.variable(j).kind;
        if (kind == VariableKind::Continuous)
        {
            continue;
        }
        const std::optional<Real> value = integer_of(kind, x[column], tolerances);
        if (!value || !inside(box, column, *value))
        {
            return false;
        }
        x[column] = *value;
    }
    return true;
}

bool integral(const Model &model, const Tolerances &tolerances, std::span<const Real> x) noexcept
{
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        if (!holds(model.variable(j).kind, x[to_size(j)], tolerances))
        {
            return false;
        }
    }
    return true;
}

bool pin(const Model &model,
         const Tolerances &tolerances,
         const tree::Box &box,
         std::span<const Real> x,
         Pins &pins)
{
    std::vector<Real> &lower = pins.lower;
    std::vector<Real> &upper = pins.upper;
    lower.assign(box.lower().begin(), box.lower().end());
    upper.assign(box.upper().begin(), box.upper().end());
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const std::size_t column = to_size(j);
        const VariableKind kind = model.variable(j).kind;
        if (kind == VariableKind::Continuous)
        {
            continue;
        }
        const Box node{.lower = lower[column], .upper = upper[column]};
        const std::optional<Real> value = pin_of(kind, x[column], node, tolerances);
        if (!value)
        {
            return false;
        }
        lower[column] = *value;
        upper[column] = *value;
    }
    return true;
}

bool better(const tree::Candidate &one, const tree::Candidate &other) noexcept
{
    if (one.objective < other.objective)
    {
        return true;
    }
    return !(other.objective < one.objective) && one.converged && !other.converged;
}

std::optional<tree::Candidate> verified(nlp::Referee &referee, Point &point)
{
    const stopping::Report &report = referee.verify(point);
    if (stopping::check_of(report, stopping::kFeasibility).verdict != stopping::Verdict::Passed)
    {
        return std::nullopt;
    }
    const bool converged = report.claim != Claim::None;
    const Real objective = referee.settle(point, report);
    return tree::Candidate{.objective = objective, .converged = converged};
}

}
