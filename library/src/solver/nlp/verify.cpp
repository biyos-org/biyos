#include "solver/nlp/verify.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/vector/norm.hpp"
#include "solver/nlp/point.hpp"
#include "solver/result.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

using stopping::Entry;

std::vector<Entry> entries_of(const ipm::Bounds &bounds, std::span<const Real> values)
{
    std::vector<Entry> entries;
    entries.reserve(values.size());
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        entries.push_back({.value = values[i],
                           .lower = bounds.lower[i],
                           .upper = bounds.upper[i],
                           .own = bounds.own[i]});
    }
    return entries;
}

Real inside(Real distance) noexcept
{
    return distance < 0.0 ? 0.0 : distance;
}

Real gap(const Entry &entry, Real multiplier) noexcept
{
    if (multiplier > 0.0 && bounded(entry.lower))
    {
        return multiplier * inside(entry.value - entry.lower);
    }
    if (multiplier < 0.0 && bounded(entry.upper))
    {
        return -multiplier * inside(entry.upper - entry.value);
    }
    return std::abs(multiplier);
}

bool equality(const Entry &entry) noexcept
{
    return identical(entry.lower, entry.upper);
}

void add_gaps(std::span<const Entry> entries,
              std::span<const Real> multipliers,
              std::vector<Real> &gaps)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (!equality(entries[i]))
        {
            gaps.push_back(gap(entries[i], multipliers[i]));
        }
    }
}

bool limited(const Entry &entry) noexcept
{
    return bounded(entry.lower) || bounded(entry.upper);
}

bool inequality(const Entry &entry) noexcept
{
    return limited(entry) && !equality(entry);
}

std::vector<Real> paired(std::span<const Entry> bounds,
                         std::span<const Entry> rows,
                         const Point &point)
{
    std::vector<Real> multipliers;
    for (std::size_t j = 0; j < bounds.size(); ++j)
    {
        if (limited(bounds[j]))
        {
            multipliers.push_back(point.bounds[j]);
        }
    }
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        if (inequality(rows[i]))
        {
            multipliers.push_back(point.rows[i]);
        }
    }
    return multipliers;
}

Real stationarity(ipm::Problem &problem, const Point &point)
{
    std::vector<Real> residual = lagrangian(problem, point.x, point.rows);
    for (std::size_t j = 0; j < residual.size(); ++j)
    {
        residual[j] -= point.bounds[j];
    }
    return linalg::infinity_norm(residual);
}

Real complementarity(std::span<const Entry> bounds, std::span<const Entry> rows, const Point &point)
{
    std::vector<Real> gaps;
    gaps.reserve(bounds.size() + rows.size());
    add_gaps(bounds, point.bounds, gaps);
    add_gaps(rows, point.rows, gaps);
    return linalg::infinity_norm(gaps);
}

std::vector<Real> rows_of(ipm::Problem &problem, std::span<const Real> x)
{
    std::vector<Real> values(to_size(problem.shape().rows));
    problem.rows(x, values);
    return values;
}

Real gradient_norm(ipm::Problem &problem, std::span<const Real> x)
{
    std::vector<Real> gradient(x.size());
    problem.gradient(x, gradient);
    return linalg::infinity_norm(gradient);
}

}

stopping::Report verify(ipm::Problem &problem,
                        const Point &point,
                        stopping::Policy &policy,
                        Timing timing)
{
    const std::vector<Entry> bounds = entries_of(problem.variable_bounds(), point.x);
    const std::vector<Entry> rows = entries_of(problem.row_bounds(), rows_of(problem, point.x));
    const std::vector<Real> multipliers = paired(bounds, rows, point);
    const stopping::Record record{
        .bounds = bounds,
        .rows = rows,
        .stationarity = stationarity(problem, point),
        .complementarity = complementarity(bounds, rows, point),
        .scales = {.gradient = gradient_norm(problem, point.x),
                   .multipliers = stopping::Multipliers{.rows = point.rows, .bounds = multipliers}},
        .iteration = std::nullopt,
        .deadline = nullptr};
    return policy.decide(record, timing);
}

}
