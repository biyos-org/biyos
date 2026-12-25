#include "programs.hpp"

#include "bases.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace biyos::test
{

namespace
{

using Range = Program::Range;

constexpr Real kCancelled = 1e-12;

Real allowed(Real bound, Real allowance)
{
    return std::isfinite(bound) ? allowance : 0.0;
}

std::vector<Range> ranges_of(const Program &program)
{
    std::vector<Range> ranges;
    for (const Program::Variable &variable : program.variables)
    {
        ranges.push_back(variable.range);
    }
    for (const Program::Row &row : program.rows)
    {
        ranges.push_back(row.range);
    }
    return ranges;
}

simplex::Bounds bounds_of(const Program &program)
{
    simplex::Bounds bounds;
    for (const Range &range : ranges_of(program))
    {
        bounds.lower.push_back(range.lower);
        bounds.upper.push_back(range.upper);
        bounds.allowances.lower.push_back(allowed(range.lower, program.allowance));
        bounds.allowances.upper.push_back(allowed(range.upper, program.allowance));
    }
    return bounds;
}

Real product(const Column &column, std::span<const Real> y)
{
    Real sum = 0.0;
    for (const Term &term : column)
    {
        sum += term.value * y[to_size(term.row)];
    }
    return sum;
}

std::vector<Real> completed(const Program &program, std::span<const Real> x)
{
    std::vector<Real> values(x.begin(), x.begin() + to_offset(program.variables.size()));
    for (const Program::Row &row : program.rows)
    {
        values.push_back(row.constant);
    }
    for (std::size_t j = 0; j < program.variables.size(); ++j)
    {
        for (const Term &term : program.variables[j].column)
        {
            values[program.variables.size() + to_size(term.row)] += term.value * x[j];
        }
    }
    return values;
}

std::vector<Real> weights_of(const Program &program, std::span<const Real> y)
{
    std::vector<Real> weights;
    for (const Program::Variable &variable : program.variables)
    {
        weights.push_back(product(variable.column, y));
    }
    for (const Real value : y)
    {
        weights.push_back(-value);
    }
    return weights;
}

std::vector<Real> sizes_of(const Program &program, std::span<const Real> y)
{
    std::vector<Real> sizes;
    for (const Program::Variable &variable : program.variables)
    {
        Real sum = 0.0;
        for (const Term &term : variable.column)
        {
            sum += std::abs(term.value * y[to_size(term.row)]);
        }
        sizes.push_back(sum);
    }
    for (const Real value : y)
    {
        sizes.push_back(std::abs(value));
    }
    return sizes;
}

std::vector<Real> reduced(const Program &program, std::span<const Real> y)
{
    std::vector<Real> d = weights_of(program, y);
    for (std::size_t j = 0; j < d.size(); ++j)
    {
        const Real cost = j < program.variables.size() ? program.variables[j].cost : 0.0;
        d[j] = cost - d[j];
    }
    return d;
}

Real farthest(std::span<const Real> left, std::span<const Real> right)
{
    Real distance = 0.0;
    for (std::size_t j = 0; j < left.size(); ++j)
    {
        distance = (std::max)(distance, std::abs(left[j] - right[j]));
    }
    return distance;
}

Real objective_of(const Program &program, std::span<const Real> x)
{
    Real sum = program.constant;
    for (std::size_t j = 0; j < program.variables.size(); ++j)
    {
        sum += program.variables[j].cost * x[j];
    }
    return sum;
}

}

simplex::Form form_of(const Program &program)
{
    std::vector<Column> columns;
    simplex::Objective objective{.costs = {}, .constant = program.constant};
    for (const Program::Variable &variable : program.variables)
    {
        columns.push_back(variable.column);
        objective.costs.push_back(variable.cost);
    }
    std::vector<Real> constants;
    for (const Program::Row &row : program.rows)
    {
        constants.push_back(row.constant);
    }
    simplex::Matrix matrix = matrix_of(to_index(program.rows.size()), columns);
    return simplex::form_of(std::move(matrix),
                            std::move(objective),
                            bounds_of(program),
                            std::move(constants));
}

Residual residual_of(const Program &program, const simplex::Point &point)
{
    const std::vector<Range> ranges = ranges_of(program);
    const std::vector<Real> x = completed(program, point.x);
    const std::vector<Real> d = reduced(program, point.y);
    Residual result;
    result.objective = objective_of(program, x);
    result.values = (std::max)(farthest(x, point.x), farthest(d, point.d));
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        const Real end = d[j] > 0.0 ? ranges[j].lower : ranges[j].upper;
        const Real outside = (std::max)(ranges[j].lower - x[j], x[j] - ranges[j].upper);
        const bool open = !std::isfinite(end);
        result.primal = (std::max)(result.primal, outside);
        result.dual = (std::max)(result.dual, open ? std::abs(d[j]) : 0.0);
        result.gap = (std::max)(result.gap, open ? 0.0 : std::abs(d[j] * (x[j] - end)));
    }
    return result;
}

void expect_optimal(const Program &program, const simplex::Outcome &outcome)
{
    ASSERT_EQ(outcome.ending, simplex::Ending::Optimal);
    EXPECT_EQ(outcome.primal.count, 0);
    EXPECT_EQ(outcome.primal.sum, 0.0);
    const Residual residual = residual_of(program, outcome.point);
    EXPECT_LE(residual.primal, 2.0 * kAllowance);
    EXPECT_LE(residual.dual, 2.0 * kAllowance);
    EXPECT_LE(residual.gap, 2.0 * kAllowance);
    EXPECT_LE(residual.values, kAllowance);
}

bool certifies(const Program &program, std::span<const Real> ray)
{
    const std::vector<Range> ranges = ranges_of(program);
    const std::vector<Real> weights = weights_of(program, ray);
    const std::vector<Real> sizes = sizes_of(program, ray);
    Real value = 0.0;
    for (std::size_t i = 0; i < program.rows.size(); ++i)
    {
        value -= ray[i] * program.rows[i].constant;
    }
    for (std::size_t j = 0; j < ranges.size(); ++j)
    {
        const Real weight = weights[j];
        const Real end = weight > 0.0 ? ranges[j].upper : ranges[j].lower;
        const bool cancelled = std::abs(weight) <= kCancelled * sizes[j];
        value -= cancelled ? 0.0 : weight * end + std::abs(weight) * program.allowance;
    }
    return ray.size() == program.rows.size() && value > 0.0;
}

}
