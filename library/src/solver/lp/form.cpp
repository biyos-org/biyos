#include "solver/lp/form.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/form/form.hpp"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::lp
{

namespace
{

simplex::Matrix matrix_of(ipm::Problem &problem, std::span<const Real> origin)
{
    const linalg::Columns &pattern = problem.jacobian_pattern();
    std::vector<Real> values(to_size(pattern.entries()));
    problem.jacobian(origin, values);
    return {.pattern = pattern, .values = std::move(values)};
}

simplex::Objective objective_of(ipm::Problem &problem, std::span<const Real> origin)
{
    std::vector<Real> costs(origin.size());
    problem.gradient(origin, costs);
    return {.costs = std::move(costs), .constant = problem.objective(origin)};
}

Real allowance_of(const Tolerances &tolerances, Real bound, Band own) noexcept
{
    return bounded(bound) ? tolerances.allowance(bound, own) : 0.0;
}

void append(simplex::Bounds &bounds, ipm::Bounds added, const Tolerances &tolerances)
{
    bounds.lower.insert(bounds.lower.end(), added.lower.begin(), added.lower.end());
    bounds.upper.insert(bounds.upper.end(), added.upper.begin(), added.upper.end());
    for (std::size_t k = 0; k < added.lower.size(); ++k)
    {
        const Band own = added.own[k];
        bounds.allowances.lower.push_back(allowance_of(tolerances, added.lower[k], own));
        bounds.allowances.upper.push_back(allowance_of(tolerances, added.upper[k], own));
    }
}

simplex::Bounds bounds_of(const ipm::Problem &problem, const Tolerances &tolerances)
{
    simplex::Bounds bounds;
    append(bounds, problem.variable_bounds(), tolerances);
    append(bounds, problem.row_bounds(), tolerances);
    return bounds;
}

std::vector<Real> constants_of(ipm::Problem &problem, std::span<const Real> origin)
{
    std::vector<Real> constants(to_size(problem.shape().rows));
    problem.rows(origin, constants);
    return constants;
}

}

simplex::Form build(ipm::Problem &problem, const Tolerances &tolerances, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "solver", "form");
    if (!problem.linear())
    {
        throw Error(ErrorKind::Internal, "simplex form", "the model is not linear");
    }
    const std::vector<Real> origin(to_size(problem.shape().variables), 0.0);
    simplex::Matrix matrix = matrix_of(problem, origin);
    simplex::Objective objective = objective_of(problem, origin);
    return simplex::form_of(std::move(matrix),
                            std::move(objective),
                            bounds_of(problem, tolerances),
                            constants_of(problem, origin));
}

}
