#include "solver/nlp/verify.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/residuals.hpp"
#include "linalg/vector/norm.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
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

void add_gaps(std::span<const Entry> entries,
              std::span<const Real> multipliers,
              stopping::Gaps &gaps) noexcept
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        add(gaps, entries[i], multipliers[i]);
    }
}

bool inequality(const Entry &entry) noexcept
{
    return limited(entry.lower, entry.upper) && !pinned(entry.lower, entry.upper);
}

void add_inequalities(std::span<const Entry> entries,
                      std::span<const Real> values,
                      std::vector<Real> &multipliers)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (inequality(entries[i]))
        {
            multipliers.push_back(values[i]);
        }
    }
}

void bound_multipliers(std::span<const Entry> bounds,
                       std::span<const Entry> rows,
                       const Point &point,
                       std::vector<Real> &multipliers)
{
    multipliers.clear();
    for (std::size_t j = 0; j < bounds.size(); ++j)
    {
        if (limited(bounds[j].lower, bounds[j].upper))
        {
            multipliers.push_back(point.bounds[j]);
        }
    }
    add_inequalities(rows, point.rows, multipliers);
}

bool releasable(const stopping::Report &report)
{
    return check_of(report, stopping::kFeasibility).verdict == stopping::Verdict::Passed &&
           check_of(report, stopping::kComplementarity).verdict == stopping::Verdict::Failed;
}

std::vector<Real> reserved(std::size_t capacity)
{
    std::vector<Real> values;
    values.reserve(capacity);
    return values;
}

bool reaches(Real side, Real value, Real error) noexcept
{
    return std::isfinite(side) && std::abs(value - side) <= error;
}

Real tightest(const Entry &entry, const Tolerances &tolerances) noexcept
{
    const Real lower =
        bounded(entry.lower) ? tolerances.allowance(entry.lower, entry.own) : kInfinity;
    const Real upper =
        bounded(entry.upper) ? tolerances.allowance(entry.upper, entry.own) : kInfinity;
    return (std::min)(lower, upper);
}

bool fails(const stopping::Report &report, std::string_view test, Real value) noexcept
{
    const auto check = std::ranges::find(report.checks, test, &stopping::Check::name);
    return check != report.checks.end() && check->verdict == stopping::Verdict::Failed &&
           value > check->threshold;
}

std::vector<Entry> first(std::vector<Entry> entries, Index count)
{
    entries.resize(to_size(count));
    return entries;
}

}

Recheck::Recheck(ipm::Problem &problem,
                 mpcc::Measure measure,
                 Magnitude magnitude,
                 const Lookup &lookup)
    : problem_(problem), lagrangian_(problem), measure_(std::move(measure)),
      magnitude_(std::move(magnitude)), tolerances_(lookup),
      bounds_(first(ipm::entries_of(problem.variable_bounds()), measure_.prefix().variables)),
      rows_(first(ipm::entries_of(problem.row_bounds()), measure_.prefix().rows)),
      values_(to_size(problem.shape().rows)),
      multipliers_(reserved(bounds_.size() + rows_.size() + measure_.sides().size())),
      residual_(bounds_.size())
{
    sum_.reserve();
    doubted_.reserve(rows_.size());
}

Real Recheck::stationarity(const Point &point, std::span<const Real> lagrangian)
{
    for (std::size_t j = 0; j < residual_.size(); ++j)
    {
        residual_[j] = lagrangian[j] - point.bounds[j];
    }
    const mpcc::Jacobian jacobian{.pattern = problem_.jacobian_pattern(),
                                  .values = lagrangian_.jacobian()};
    measure_.take_from(residual_, point.rows, jacobian);
    return linalg::infinity_norm(residual_);
}

stopping::Gaps Recheck::gaps_of(const Point &point) const noexcept
{
    stopping::Gaps gaps;
    add_gaps(bounds_, point.bounds, gaps);
    add_gaps(rows_, point.rows, gaps);
    add_gaps(measure_.sides(), measure_.multipliers(), gaps);
    return gaps;
}

void Recheck::hand_over(Point &point) const noexcept
{
    measure_.hand_over(bounds_, point.bounds);
}

bool Recheck::distant() const noexcept
{
    return distant_;
}

bool Recheck::blamed(const stopping::Report &report, std::span<const Real> multipliers) const
{
    stopping::Gaps gaps;
    for (const std::size_t i : doubted_)
    {
        const Entry &row = rows_[i];
        if (!tolerances_.satisfies(row.value, row.lower, row.upper, row.own))
        {
            return true;
        }
        add(gaps, row, multipliers[i]);
    }
    return fails(report, stopping::kComplementarity, gaps.inside.largest) ||
           fails(report, stopping::kGap, gaps.inside.total);
}

void Recheck::sharpen(std::span<const Real> x)
{
    doubted_.clear();
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        const Entry &row = rows_[i];
        if (!magnitude_.covers(i) || !limited(row.lower, row.upper))
        {
            continue;
        }
        const auto [lower, upper] = tolerances_.accepted(row.lower, row.upper, row.own);
        const Real error = magnitude_.of(i, x).error();
        if (reaches(lower, values_[i], error) || reaches(upper, values_[i], error))
        {
            values_[i] = magnitude_.exact(i, x, sum_).value_or(values_[i]);
            if (error > tightest(row, tolerances_))
            {
                doubted_.push_back(i);
            }
        }
    }
}

stopping::Record Recheck::take(const Point &point)
{
    sharpen(point.x);
    measure_.place(point.x);
    place(point.x, bounds_);
    place(values_, rows_);
    stopping::Record record;
    record.bounds = bounds_;
    record.rows = rows_;
    record.complements = measure_.entries();
    return record;
}

Excuse Recheck::excuse() const noexcept
{
    return {.gain = record_.missed.total, .allowed = gap_threshold(record_, tolerances_)};
}

std::optional<Trial> Recheck::trial(const Point &point, stopping::Policy &policy, Timing timing)
{
    const Real objective = problem_.trial(point.x, values_);
    if (!std::isfinite(objective))
    {
        return std::nullopt;
    }
    const stopping::Check &feasibility =
        check_of(policy.decide(take(point), timing), stopping::kFeasibility);
    if (std::isnan(feasibility.value))
    {
        return std::nullopt;
    }
    return Trial{.objective = objective, .feasibility = feasibility.verdict};
}

Real Recheck::share(const Point &point)
{
    problem_.rows(point.x, values_);
    return stopping::share_of(take(point), tolerances_);
}

const stopping::Report &Recheck::verify(const Point &point,
                                        stopping::Misses misses,
                                        stopping::Policy &policy,
                                        Timing timing)
{
    problem_.rows(point.x, values_);
    take(point);
    const std::span<const Real> lagrangian = lagrangian_.residual(point.x, point.rows);
    const Evaluated evaluated{.lagrangian = lagrangian,
                              .gradient = linalg::infinity_norm(lagrangian_.gradient(point.x)),
                              .objective = problem_.objective(point.x),
                              .misses = misses};
    const stopping::Report &report = judge(point, evaluated, policy, timing);
    const Real threshold = check_of(report, stopping::kComplementarity).threshold;
    if (!releasable(report) || !measure_.release(threshold))
    {
        return report;
    }
    return judge(point, evaluated, policy, timing);
}

const stopping::Report &Recheck::judge(const Point &point,
                                       const Evaluated &evaluated,
                                       stopping::Policy &policy,
                                       Timing timing)
{
    const Real stationary = stationarity(point, evaluated.lagrangian);
    bound_multipliers(bounds_, rows_, point, multipliers_);
    add_inequalities(measure_.sides(), measure_.multipliers(), multipliers_);
    const stopping::Gaps gaps = gaps_of(point);
    record_ = {
        .bounds = bounds_,
        .rows = rows_,
        .complements = measure_.entries(),
        .corners = measure_.corners(),
        .stationarity = stationary,
        .complementarity = gaps.inside.largest,
        .charge = std::nullopt,
        .gap = gaps.inside.total,
        .missed =
            evaluated.misses == stopping::Misses::Counted ? gaps.missed : stopping::Products{},
        .ray = std::nullopt,
        .scales = {.gradient = evaluated.gradient,
                   .multipliers = stopping::Multipliers{.rows = point.rows, .bounds = multipliers_},
                   .objective = evaluated.objective,
                   .restoration = std::nullopt},
        .iteration = std::nullopt,
        .deadline = nullptr};
    const stopping::Report &report = policy.decide(record_, timing);
    distant_ = report.claim == Claim::None && blamed(report, point.rows);
    return report;
}

void cut(Point &point, mpcc::Prefix prefix)
{
    point.x.resize(to_size(prefix.variables));
    point.bounds.resize(to_size(prefix.variables));
    point.rows.resize(to_size(prefix.rows));
}

}
