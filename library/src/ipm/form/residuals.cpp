#include "ipm/form/residuals.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

using stopping::Entry;

namespace
{

Parts parts_of(Counts counts)
{
    return {.x = std::vector<Real>(to_size(counts.variables)),
            .s = std::vector<Real>(to_size(counts.slacks))};
}

void dual_s(const Form &form, const Iterate &iterate, std::span<Real> out)
{
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = iterate.lambda[to_size(members[k])];
    }
}

Bounds bounds_of(const Records &records) noexcept
{
    return {.lower = records.box.lower, .upper = records.box.upper, .own = records.own};
}

Real extent_of(const Iterate &iterate) noexcept
{
    return linalg::one_norm(iterate.x) + linalg::one_norm(iterate.s);
}

Real coefficient_of(const Values &values, const Iterate &iterate) noexcept
{
    const Real unit = iterate.w.empty() ? 0.0 : 1.0;
    return (std::max)(linalg::infinity_norm(values.jacobian), unit);
}

Real magnitude_of(Real coefficient, const Iterate &iterate) noexcept
{
    const std::array<Real, 2> multipliers{linalg::infinity_norm(iterate.lambda),
                                          linalg::infinity_norm(iterate.w)};
    return coefficient * linalg::infinity_norm(multipliers);
}

Real weight_of(Real lower, Real upper, Band own, const Tolerances &tolerances) noexcept
{
    if (!bounded(lower))
    {
        return tolerances.weight(upper, own);
    }
    if (!bounded(upper))
    {
        return tolerances.weight(lower, own);
    }
    return (std::min)(tolerances.weight(lower, own), tolerances.weight(upper, own));
}

void add_terms(const linalg::Columns &columns,
               std::span<const Real> values,
               std::span<const Real> x,
               std::span<Real> sums) noexcept
{
    for (Index j = 0; j < columns.width(); ++j)
    {
        const Offset end = columns.starts()[to_size(j) + 1];
        for (Offset p = columns.starts()[to_size(j)]; p < end; ++p)
        {
            const std::size_t at = to_size(p);
            sums[to_size(columns.rows()[at])] += std::abs(values[at] * x[to_size(j)]);
        }
    }
}

Real drift_of(const Form &form, std::span<const Real> lambda) noexcept
{
    const std::span<const Index> slots = form.layout().rows.slots;
    const std::span<const Real> targets = form.relaxed().targets;
    const std::span<const Real> bounds = form.original().rows.box.lower;
    Real sum = 0.0;
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i] == kNone)
        {
            sum += lambda[i] * (targets[i] - bounds[i]);
        }
    }
    return sum;
}

std::vector<Real> weights_of(const Records &rows, const Tolerances &tolerances)
{
    std::vector<Real> weights;
    weights.reserve(rows.own.size());
    for (std::size_t i = 0; i < rows.own.size(); ++i)
    {
        weights.push_back(weight_of(rows.box.lower[i], rows.box.upper[i], rows.own[i], tolerances));
    }
    return weights;
}

}

Violation::Violation(const Form &form, const Tolerances &tolerances)
    : weights_(weights_of(form.original().rows, tolerances)), tolerances_(tolerances)
{
}

std::span<const Real> Violation::weights() const noexcept
{
    return weights_;
}

Real Violation::norm(std::span<const Real> primal) const noexcept
{
    Real sum = 0.0;
    for (std::size_t i = 0; i < primal.size(); ++i)
    {
        sum += std::abs(primal[i]) / weights_[i];
    }
    return sum;
}

Real Violation::price(std::span<const Real> lambda) const noexcept
{
    Real largest = 0.0;
    for (std::size_t i = 0; i < lambda.size(); ++i)
    {
        largest = (std::max)(largest, std::abs(lambda[i]) * weights_[i]);
    }
    return largest;
}

Real Violation::noise(const Form &form,
                      const Values &values,
                      const Iterate &iterate,
                      std::span<Real> magnitudes) const noexcept
{
    expand(form.layout().rows, iterate.s, form.relaxed().targets, magnitudes);
    for (std::size_t i = 0; i < magnitudes.size(); ++i)
    {
        magnitudes[i] = std::abs(values.rows[i]) + std::abs(magnitudes[i]);
    }
    add_terms(form.jacobian_pattern(), values.jacobian, iterate.x, magnitudes);
    return tolerances_.noise(norm(magnitudes));
}

void slopes(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out)
{
    linalg::multiply_transposed(form.jacobian_pattern(), values.jacobian, iterate.lambda, out);
    for (std::size_t j = 0; j < out.size(); ++j)
    {
        out[j] = values.gradient[j] - out[j];
    }
}

void primal(const Form &form,
            std::span<const Real> rows,
            std::span<const Real> s,
            std::span<Real> out) noexcept
{
    expand(form.layout().rows, s, form.relaxed().targets, out);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = rows[i] - out[i];
    }
}

std::vector<Entry> entries_of(const Bounds &bounds)
{
    std::vector<Entry> entries;
    entries.reserve(bounds.own.size());
    for (std::size_t i = 0; i < bounds.own.size(); ++i)
    {
        entries.push_back({.value = 0.0,
                           .lower = bounds.lower[i],
                           .upper = bounds.upper[i],
                           .own = bounds.own[i]});
    }
    return entries;
}

Residuals::Residuals(Counts counts, Index duals)
    : dual(parts_of(counts)), primal(to_size(counts.rows)), scratch(to_size(duals)),
      gaps(to_size(duals))
{
}

void measure(const Form &form,
             const Blocks &blocks,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "residuals");
    slopes(form, values, iterate, residuals.dual.x);
    dual_s(form, iterate, residuals.dual.s);
    blocks.subtract_transposed(iterate.w, residuals.dual.x, residuals.dual.s);
    primal(form, values.rows, iterate.s, residuals.primal);
    blocks.select(iterate.x, iterate.s, residuals.scratch);
    blocks.gaps(residuals.scratch, iterate.w, mu, residuals.gaps);
}

Recorder::Recorder(const Form &form, const Blocks &blocks)
    : form_(form), blocks_(blocks), linear_(form.linear()),
      x_(form.original().variables.own.size()), u_(to_size(blocks.size())),
      gaps_(to_size(blocks.size())), net_(parts_of(form.counts())),
      charges_(to_size(form.counts().slacks)), ray_residual_(to_size(form.counts().variables)),
      bounds_(entries_of(bounds_of(form.original().variables))),
      rows_(entries_of(bounds_of(form.original().rows)))
{
}

Real Recorder::charge(const Iterate &iterate) noexcept
{
    blocks_.multiply_transposed(iterate.w, net_.x, net_.s);
    const std::span<const Index> members = form_.layout().rows.members;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        charges_[k] = stopping::product_of(rows_[to_size(members[k])], net_.s[k]);
    }
    return linalg::infinity_norm(charges_);
}

stopping::Ray Recorder::ray_of(const Values &values,
                               const Iterate &iterate,
                               const Residuals &residuals) noexcept
{
    if (!coefficient_)
    {
        coefficient_ = coefficient_of(values, iterate);
    }
    for (std::size_t j = 0; j < ray_residual_.size(); ++j)
    {
        ray_residual_[j] = residuals.dual.x[j] - values.gradient[j];
    }
    const std::array<Real, 2> residual{linalg::infinity_norm(ray_residual_),
                                       linalg::infinity_norm(residuals.dual.s)};
    const Real weighted = std::inner_product(iterate.lambda.begin(),
                                             iterate.lambda.end(),
                                             residuals.primal.begin(),
                                             0.0);
    const Real products = std::accumulate(gaps_.begin(), gaps_.end(), 0.0);
    return {.residual = linalg::infinity_norm(residual),
            .support = -(weighted + drift_of(form_, iterate.lambda)) - products,
            .extent = extent_of(iterate),
            .magnitude = magnitude_of(*coefficient_, iterate)};
}

stopping::Record Recorder::record(const Values &values,
                                  const Iterate &iterate,
                                  const Residuals &residuals,
                                  Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "record");
    form_.expand(iterate.x, x_);
    for (std::size_t j = 0; j < bounds_.size(); ++j)
    {
        bounds_[j].value = x_[j];
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        rows_[i].value = values.rows[i];
    }
    blocks_.select(iterate.x, iterate.s, u_);
    blocks_.gaps(u_, iterate.w, 0.0, gaps_);
    const std::array<Real, 2> duals{linalg::infinity_norm(residuals.dual.x),
                                    linalg::infinity_norm(residuals.dual.s)};
    return {.bounds = bounds_,
            .rows = rows_,
            .stationarity = linalg::infinity_norm(duals),
            .complementarity = linalg::infinity_norm(gaps_),
            .charge = charge(iterate),
            .gap = linalg::one_norm(gaps_),
            .pairs = blocks_.size(),
            .ray = linear_ ? std::optional(ray_of(values, iterate, residuals)) : std::nullopt,
            .scales = {.gradient = linalg::infinity_norm(values.gradient),
                       .multipliers =
                           stopping::Multipliers{.rows = iterate.lambda, .bounds = iterate.w},
                       .objective = values.objective,
                       .restoration = values.restoration},
            .iteration = std::nullopt,
            .deadline = nullptr};
}

}
