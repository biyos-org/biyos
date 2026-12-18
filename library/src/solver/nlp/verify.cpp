#include "solver/nlp/verify.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "linalg/vector/norm.hpp"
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

void place(std::span<const Real> values, std::span<Entry> entries) noexcept
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        entries[i].value = values[i];
    }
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

void add_gaps(std::span<const Entry> entries,
              std::span<const Real> multipliers,
              std::vector<Real> &gaps)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (!pinned(entries[i].lower, entries[i].upper))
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
    return limited(entry) && !pinned(entry.lower, entry.upper);
}

void bound_multipliers(std::span<const Entry> bounds,
                       std::span<const Entry> rows,
                       const Point &point,
                       std::vector<Real> &multipliers)
{
    multipliers.clear();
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
}

void gaps_of(std::span<const Entry> bounds,
             std::span<const Entry> rows,
             const Point &point,
             std::vector<Real> &gaps)
{
    gaps.clear();
    add_gaps(bounds, point.bounds, gaps);
    add_gaps(rows, point.rows, gaps);
}

std::vector<Real> reserved(std::size_t capacity)
{
    std::vector<Real> values;
    values.reserve(capacity);
    return values;
}

}

Recheck::Recheck(ipm::Problem &problem)
    : problem_(problem), lagrangian_(problem), bounds_(ipm::entries_of(problem.variable_bounds())),
      rows_(ipm::entries_of(problem.row_bounds())), values_(rows_.size()),
      multipliers_(reserved(bounds_.size() + rows_.size())),
      gaps_(reserved(bounds_.size() + rows_.size())), residual_(bounds_.size())
{
}

Real Recheck::stationarity(const Point &point)
{
    const std::span<const Real> lagrangian = lagrangian_.residual(point.x, point.rows);
    for (std::size_t j = 0; j < residual_.size(); ++j)
    {
        residual_[j] = lagrangian[j] - point.bounds[j];
    }
    return linalg::infinity_norm(residual_);
}

const stopping::Report &Recheck::verify(const Point &point, stopping::Policy &policy, Timing timing)
{
    problem_.rows(point.x, values_);
    place(point.x, bounds_);
    place(values_, rows_);
    bound_multipliers(bounds_, rows_, point, multipliers_);
    gaps_of(bounds_, rows_, point, gaps_);
    const stopping::Record record{
        .bounds = bounds_,
        .rows = rows_,
        .stationarity = stationarity(point),
        .complementarity = linalg::infinity_norm(gaps_),
        .gap = linalg::one_norm(gaps_),
        .ray = std::nullopt,
        .scales = {.gradient = linalg::infinity_norm(lagrangian_.gradient(point.x)),
                   .multipliers = stopping::Multipliers{.rows = point.rows, .bounds = multipliers_},
                   .objective = problem_.objective(point.x),
                   .restoration = std::nullopt},
        .iteration = std::nullopt,
        .deadline = nullptr};
    return policy.decide(record, timing);
}

}
