#include "bound.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/solve.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/point.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using biyos::ipm::Bounds;
using biyos::solver::Point;
using biyos::solver::nlp::Bound;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Proved;

constexpr Real kStep = 1.0 / 16.0;
constexpr std::array kCost{-1.0, -2.0};
constexpr std::array kMatrix{std::array{1.0, 1.0}, std::array{1.0, -1.0}};

Real widened(std::span<const Real> weights, const Bounds &ranges, const Tolerances &tolerances)
{
    Real total = 0.0;
    for (std::size_t k = 0; k < weights.size(); ++k)
    {
        const Real side = weights[k] > 0.0 ? ranges.lower[k] : ranges.upper[k];
        if (std::isfinite(side))
        {
            total += std::abs(weights[k]) * tolerances.allowance(side, ranges.own[k]);
        }
    }
    return total;
}

Real product(Real multiplier, Real value, Real lower, Real upper) noexcept
{
    if (multiplier > 0.0)
    {
        return std::abs(multiplier * (value - lower));
    }
    if (multiplier < 0.0)
    {
        return std::abs(multiplier * (value - upper));
    }
    return 0.0;
}

Real reach(Real value, Real lower, Real upper) noexcept
{
    const Real below = std::isfinite(lower) ? std::abs(value - lower) : 0.0;
    const Real above = std::isfinite(upper) ? std::abs(value - upper) : 0.0;
    return (std::max)(below, above);
}

}

Model lp(ObjectiveSense sense)
{
    const Real sign = sense == ObjectiveSense::Maximize ? -1.0 : 1.0;
    Model model;
    model.add_variables(std::array{continuous(0.0, 3.0), continuous(0.0, 5.0)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 2, 4, 6},
                        {{.variable = 0, .coefficient = sign * kCost[0]},
                         {.variable = 1, .coefficient = sign * kCost[1]},
                         {.variable = 0, .coefficient = kMatrix[0][0]},
                         {.variable = 1, .coefficient = kMatrix[0][1]},
                         {.variable = 0, .coefficient = kMatrix[1][0]},
                         {.variable = 1, .coefficient = kMatrix[1][1]}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 4.0},
                                     Constraint{.function = 2, .lower = -2.0, .upper = kInfinity}});
    add_objective(model, 0, sense);
    return model;
}

Model qp()
{
    Model model;
    model.add_variables(std::array{continuous(-3.0, 3.0), continuous(-3.0, 3.0)});
    model.add_functions(std::array{5.0, 0.0},
                        std::array<Offset, 3>{0, 2, 4},
                        {{.variable = 0, .coefficient = -2.0},
                         {.variable = 1, .coefficient = -4.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 0, .column = 0, .coefficient = 1.0}, {.row = 1, .column = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 2.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model ledge(Real side, Real upper)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, upper)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = side, .upper = kInfinity}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model chain(Real sign, const Variable &link)
{
    Model model;
    model.add_variables(std::array{link, link, link});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 3, 5, 7},
                        {{.variable = 0, .coefficient = sign * kLinks[0]},
                         {.variable = 1, .coefficient = sign * kLinks[1]},
                         {.variable = 2, .coefficient = -sign * (kLinks[0] + kLinks[1])},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 2, .coefficient = -1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 2, .coefficient = -1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 0.0, .upper = 0.0},
                                     Constraint{.function = 2, .lower = 0.0, .upper = 0.0}});
    add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Harness::Harness(Model built, solver::nlp::Region chosen)
    : model(std::move(built)), region(chosen), reduction(reduction_of(model)),
      presolved(problem, reduction, engine), form(ipm::Form::build(presolved, lookup, timing))
{
    solver::add_bricks(env.registry(), env.pool());
}

Point Harness::solve()
{
    const Deadline deadline(lookup, env.clock(), env.interrupt());
    const std::vector<Real> start = solver::nlp::starts_of(model, Family::Variable);
    const ipm::Outcome outcome = ipm::solve(form,
                                            {.start = start},
                                            env.registry(),
                                            lookup,
                                            Stopping::Kkt,
                                            deadline,
                                            timing,
                                            nullptr);
    return solver::nlp::Expansion(form, presolved).point_of(outcome.iterate);
}

Proved Harness::proved(bool objective)
{
    sides.assign(to_size(model.n_constraints()), kBoth);
    return {.objective = objective, .rows = sides};
}

Bound Harness::bound(const Proved &flags)
{
    return {problem, model, lookup, flags, region};
}

Estimate Harness::estimate(const Proved &flags, std::span<const Real> x, std::span<const Real> rows)
{
    return bound(flags).estimate(node(x, rows), timing);
}

Estimate Harness::estimate(std::span<const Real> x, std::span<const Real> rows)
{
    return estimate(proved(), x, rows);
}

bool Harness::infeasible(std::span<const Real> x, std::span<const Real> rows)
{
    return bound(proved()).refutation(node(x, rows), timing).has_value();
}

Bound::Node Harness::node(std::span<const Real> x, std::span<const Real> rows) const
{
    return {.box = problem.variable_bounds(), .x = x, .rows = rows};
}

bool Harness::feasible(std::span<const Real> x)
{
    std::vector<Real> values(to_size(model.n_constraints()));
    problem.rows(x, values);
    const Bounds rows = problem.row_bounds();
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (!tolerances.satisfies(values[i], rows.lower[i], rows.upper[i], rows.own[i]))
        {
            return false;
        }
    }
    return true;
}

Real Harness::brute(const Window &window)
{
    Real best = kInfinity;
    for (Real a = window.lower[0]; a <= window.upper[0]; a += kStep)
    {
        for (Real b = window.lower[1]; b <= window.upper[1]; b += kStep)
        {
            const std::array x{a, b};
            if (feasible(x))
            {
                best = (std::min)(best, problem.objective(x));
            }
        }
    }
    return best;
}

Real Harness::widening(std::span<const Real> rows) const
{
    return widened(rows, problem.row_bounds(), tolerances);
}

Real Harness::shortfall(const Point &point)
{
    solver::nlp::Lagrangian lagrangian(problem);
    const std::span<const Real> residual = lagrangian.residual(point.x, point.rows);
    const Bounds box = problem.variable_bounds();
    Real total = widening(point.rows) + widened(residual, box, tolerances);
    for (std::size_t j = 0; j < residual.size(); ++j)
    {
        const Real drift = std::abs(residual[j] - point.bounds[j]);
        total += product(point.bounds[j], point.x[j], box.lower[j], box.upper[j]);
        total += drift * reach(point.x[j], box.lower[j], box.upper[j]);
    }
    std::vector<Real> values(point.rows.size());
    problem.rows(point.x, values);
    const Bounds ranges = problem.row_bounds();
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        total += product(point.rows[i], values[i], ranges.lower[i], ranges.upper[i]);
    }
    return total;
}

Real Harness::gap(Real optimum) const
{
    const Real scale = (std::max)(1.0, std::abs(optimum));
    return stopping::threshold_of(scale, tolerances.gap());
}

}
