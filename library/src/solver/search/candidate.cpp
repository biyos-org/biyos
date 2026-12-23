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

#include <cstddef>
#include <optional>
#include <span>

namespace biyos::solver::search
{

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
