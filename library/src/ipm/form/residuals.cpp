#include "ipm/form/residuals.hpp"

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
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
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

using stopping::Entry;
using stopping::Pull;

namespace
{

void dual_s(const Form &form, const Iterate &iterate, std::span<Real> out)
{
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = iterate.lambda[to_size(members[k])];
    }
}

Real coefficient_of(const Values &values, const Iterate &iterate) noexcept
{
    const Real unit = iterate.w.empty() ? 0.0 : 1.0;
    return (std::max)(linalg::infinity_norm(values.jacobian), unit);
}

Real magnitude_of(Real coefficient,
                  std::span<const Real> rows,
                  std::span<const Real> variables) noexcept
{
    const std::array<Real, 2> multipliers{linalg::infinity_norm(rows),
                                          linalg::infinity_norm(variables)};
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

void row_terms(const Form &form,
               const Values &values,
               const Iterate &iterate,
               std::span<Real> out) noexcept
{
    expand(form.layout().rows, iterate.s, form.relaxed().targets, out);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = std::abs(values.rows[i]) + std::abs(out[i]);
    }
    add_terms(form.jacobian_pattern(), values.jacobian, iterate.x, out);
}

void column_terms(const Form &form,
                  const Values &values,
                  const Iterate &iterate,
                  std::span<Real> sums) noexcept
{
    const linalg::Columns &columns = form.jacobian_pattern();
    for (Index j = 0; j < columns.width(); ++j)
    {
        Real &sum = sums[to_size(j)];
        sum = std::abs(sum) + std::abs(values.gradient[to_size(j)]);
        const Offset end = columns.starts()[to_size(j) + 1];
        for (Offset p = columns.starts()[to_size(j)]; p < end; ++p)
        {
            const std::size_t at = to_size(p);
            sum += std::abs(values.jacobian[at] * iterate.lambda[to_size(columns.rows()[at])]);
        }
    }
}

void slack_terms(const Form &form, const Iterate &iterate, std::span<Real> sums) noexcept
{
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < sums.size(); ++k)
    {
        sums[k] = std::abs(sums[k]) + std::abs(iterate.lambda[to_size(members[k])]);
    }
}

Real nearest(const Entry &entry, Real rounding) noexcept
{
    const Real inside = std::clamp(entry.value, entry.lower, entry.upper);
    return std::clamp(inside, entry.value - rounding, entry.value + rounding);
}

void add_magnitudes(const Form &form,
                    const Blocks &blocks,
                    const Values &values,
                    const Iterate &iterate,
                    Residuals &sums) noexcept
{
    std::ranges::transform(iterate.w, sums.scratch.begin(), [](Real w) { return std::abs(w); });
    blocks.multiply_transposed(sums.scratch, sums.dual.x, sums.dual.s);
    column_terms(form, values, iterate, sums.dual.x);
    slack_terms(form, iterate, sums.dual.s);
    row_terms(form, values, iterate, sums.primal);
}

template <typename Error> void to_errors(Residuals &sums, Error error) noexcept
{
    for (const std::span<Real> part :
         {std::span(sums.dual.x), std::span(sums.dual.s), std::span(sums.primal)})
    {
        std::ranges::transform(part, part.begin(), error);
    }
}

void add(Pull &total, const Pull &pull) noexcept
{
    total.distance += pull.distance;
    total.allowance += pull.allowance;
}

Pull capped(Pull pull, Real multiplier, const Entry &entry, Extent extent) noexcept
{
    const Real room = multiplier > 0.0 ? entry.lower - extent.lower : extent.upper - entry.upper;
    if (bounded(room))
    {
        pull.allowance = (std::min)(pull.allowance, std::abs(multiplier) * room);
    }
    return pull;
}

Pull pull_of(const Entry &entry,
             Real multiplier,
             Extent extent,
             const Tolerances &tolerances) noexcept
{
    return capped(stopping::pull_of(entry, multiplier, tolerances), multiplier, entry, extent);
}

Real fall_of(const Entry &entry, Real slope, Extent extent, const Tolerances &tolerances) noexcept
{
    const Real scaled = std::abs(slope) * Tolerances::scale_of(entry.value);
    if (!stopping::binds(entry, -slope))
    {
        return scaled;
    }
    const Pull pull = pull_of(entry, -slope, extent, tolerances);
    return (std::min)(scaled, pull.allowance - pull.distance);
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

Real Evidence::share() const noexcept
{
    return pull.distance / pull.allowance;
}

Real Evidence::excess() const noexcept
{
    return rows.distance - rows.allowance;
}

Proof Evidence::proof() const noexcept
{
    const bool certified = pull.distance <= pull.allowance || excess() > fall;
    return certified ? Proof::Local : Proof::Open;
}

Parts parts_of(Counts counts)
{
    return {.x = std::vector<Real>(to_size(counts.variables)),
            .s = std::vector<Real>(to_size(counts.slacks))};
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

Real Violation::slope(const Form &form,
                      const Values &values,
                      const Iterate &direction,
                      std::span<const Real> primal,
                      std::span<Real> change) const noexcept
{
    linalg::multiply(form.jacobian_pattern(), values.jacobian, direction.x, change);
    const std::vector<Index> &members = form.layout().rows.members;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        change[to_size(members[k])] -= direction.s[k];
    }
    Real sum = 0.0;
    for (std::size_t i = 0; i < primal.size(); ++i)
    {
        const Real along = primal[i] < 0.0 ? -change[i] : change[i];
        sum += (std::abs(primal[i]) > 0.0 ? along : std::abs(change[i])) / weights_[i];
    }
    return sum;
}

Real Violation::noise(const Form &form,
                      const Values &values,
                      const Iterate &iterate,
                      std::span<Real> magnitudes) const noexcept
{
    row_terms(form, values, iterate, magnitudes);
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

Real stationarity_of(const Parts &dual) noexcept
{
    const std::array<Real, 2> norms{linalg::infinity_norm(dual.x), linalg::infinity_norm(dual.s)};
    return linalg::infinity_norm(norms);
}

Real stationarity_of(const Parts &dual, const Parts &rounding) noexcept
{
    const std::array<Real, 2> norms{linalg::excess_norm(dual.x, rounding.x),
                                    linalg::excess_norm(dual.s, rounding.s)};
    return linalg::infinity_norm(norms);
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

std::vector<Entry> entries_of(const Records &records)
{
    return entries_of(
        Bounds{.lower = records.box.lower, .upper = records.box.upper, .own = records.own});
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

void measure_noise(const Form &form,
                   const Blocks &blocks,
                   const Values &values,
                   const Iterate &iterate,
                   const Tolerances &tolerances,
                   Residuals &noise) noexcept
{
    add_magnitudes(form, blocks, values, iterate, noise);
    to_errors(noise, [&tolerances](Real sum) { return tolerances.noise(sum); });
}

void measure_rounding(const Form &form,
                      const Blocks &blocks,
                      const Values &values,
                      const Iterate &iterate,
                      Residuals &rounding) noexcept
{
    add_magnitudes(form, blocks, values, iterate, rounding);
    to_errors(rounding, Tolerances::roundoff);
    blocks.select(iterate.x, iterate.s, rounding.scratch);
    blocks.rounding(rounding.scratch, iterate.w, rounding.gaps);
}

Recorder::Recorder(const Form &form, const Blocks &blocks, const Tolerances &tolerances)
    : form_(form), blocks_(blocks), tolerances_(tolerances), linear_(form.linear()),
      x_(form.original().variables.own.size()), u_(to_size(blocks.size())),
      gaps_(to_size(blocks.size())), net_(parts_of(form.counts())), prices_(net_),
      charges_(to_size(form.counts().slacks)), margins_(charges_.size()),
      loose_(to_size(form.counts().rows)),
      farkas_{.rows = std::vector<Real>(to_size(form.counts().rows)),
              .residual = std::vector<Real>(to_size(form.counts().variables))},
      bounds_(entries_of(form.original().variables)), rows_(entries_of(form.original().rows)),
      near_(rows_)
{
    sum_.reserve();
}

void Recorder::place(const Values &values, std::span<const Real> x) noexcept
{
    form_.expand(x, x_);
    for (std::size_t j = 0; j < bounds_.size(); ++j)
    {
        bounds_[j].value = x_[j];
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        rows_[i].value = values.rows[i];
    }
}

Real Recorder::charge() noexcept
{
    const std::span<const Index> members = form_.layout().rows.members;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        const Entry &row = rows_[to_size(members[k])];
        const bool missed = stopping::missed(row, net_.s[k]);
        charges_[k] = missed ? 0.0 : stopping::product_of(row, net_.s[k]);
    }
    return linalg::infinity_norm(charges_);
}

Real Recorder::held_gap() const noexcept
{
    return linalg::one_norm(gaps_);
}

const Parts &Recorder::net() const noexcept
{
    return net_;
}

std::span<const Real> Recorder::loose(std::span<const Real> lambda) noexcept
{
    for (const Index i : form_.layout().rows.members)
    {
        const std::size_t row = to_size(i);
        loose_[row] = stopping::loose_of(rows_[row], lambda[row], tolerances_);
    }
    return loose_;
}

stopping::Gaps Recorder::priced(const Iterate &prices) noexcept
{
    blocks_.multiply_transposed(prices.w, prices_.x, prices_.s);
    return gaps_of(prices_, prices.lambda);
}

stopping::Gaps Recorder::gaps_of(const Parts &net, std::span<const Real> lambda) const noexcept
{
    const Layout &layout = form_.layout();
    stopping::Gaps gaps;
    for (std::size_t j = 0; j < net.x.size(); ++j)
    {
        add(gaps, bounds_[to_size(layout.variables.members[j])], net.x[j]);
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        const Index slot = layout.rows.slots[i];
        add(gaps, rows_[i], slot == kNone ? lambda[i] : net.s[to_size(slot)]);
    }
    return gaps;
}

stopping::Record Recorder::beyond(stopping::Record record,
                                  const Residuals &residuals,
                                  const Residuals &rounding) noexcept
{
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        near_[i] = rows_[i];
        near_[i].value = nearest(rows_[i], rounding.primal[i]);
    }
    const std::span<const Index> members = form_.layout().rows.members;
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        margins_[k] = rounding.primal[to_size(members[k])] * std::abs(net_.s[k]);
    }
    record.rows = near_;
    record.stationarity = stationarity_of(residuals.dual, rounding.dual);
    record.complementarity = linalg::excess_norm(gaps_, rounding.gaps);
    record.charge = linalg::excess_norm(charges_, margins_);
    record.missed = {};
    return record;
}

bool Recorder::within(std::span<const Real> rounding) const noexcept
{
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        const Real value = nearest(rows_[i], rounding[i]);
        if (!(value >= rows_[i].lower && value <= rows_[i].upper))
        {
            return false;
        }
    }
    return true;
}

Real Recorder::support() const noexcept
{
    const std::span<const Index> members = form_.layout().variables.members;
    Real sum = 0.0;
    for (std::size_t j = 0; j < members.size(); ++j)
    {
        sum += stopping::support_of(bounds_[to_size(members[j])], net_.x[j], tolerances_);
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        sum += stopping::support_of(rows_[i], farkas_.rows[i], tolerances_);
    }
    return sum;
}

stopping::Ray Recorder::ray_of(const Values &values, const Iterate &iterate) noexcept
{
    if (!coefficient_)
    {
        coefficient_ = coefficient_of(values, iterate);
    }
    stopping::supported(rows_, iterate.lambda, farkas_.rows);
    linalg::multiply_transposed(form_.jacobian_pattern(),
                                values.jacobian,
                                farkas_.rows,
                                farkas_.residual);
    for (std::size_t j = 0; j < farkas_.residual.size(); ++j)
    {
        farkas_.residual[j] += net_.x[j];
    }
    return {.residual = linalg::infinity_norm(farkas_.residual),
            .support = support(),
            .extent = linalg::one_norm(iterate.x),
            .magnitude = magnitude_of(*coefficient_, farkas_.rows, net_.x)};
}

Real Recorder::slope_of(const Values &values, std::size_t variable)
{
    const linalg::Columns &columns = form_.jacobian_pattern();
    sum_.clear();
    for (Offset p = columns.starts()[variable]; p < columns.starts()[variable + 1]; ++p)
    {
        const std::size_t at = to_size(p);
        sum_.add_product(values.jacobian[at], farkas_.rows[to_size(columns.rows()[at])]);
    }
    return sum_.value();
}

Evidence Recorder::evidence(const Values &values, const Iterate &iterate, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "evidence");
    place(values, iterate.x);
    blocks_.multiply_transposed(iterate.w, net_.x, net_.s);
    stopping::supported(rows_, iterate.lambda, farkas_.rows);
    Evidence evidence;
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        add(evidence.rows, stopping::pull_of(rows_[i], iterate.lambda[i], tolerances_));
    }
    evidence.pull = evidence.rows;
    const std::span<const Index> members = form_.layout().variables.members;
    const std::span<const Extent> extents = form_.original().variables.extents;
    for (std::size_t j = 0; j < members.size(); ++j)
    {
        const std::size_t own = to_size(members[j]);
        const Entry &bound = bounds_[own];
        add(evidence.pull, pull_of(bound, net_.x[j], extents[own], tolerances_));
        evidence.fall += fall_of(bound, slope_of(values, j), extents[own], tolerances_);
    }
    return evidence;
}

Real Recorder::share(const Values &values, std::span<const Real> x) noexcept
{
    place(values, x);
    Real worst = 0.0;
    for (const std::span<const Entry> entries :
         {std::span<const Entry>(rows_), std::span<const Entry>(bounds_)})
    {
        for (const Entry &entry : entries)
        {
            worst = (std::max)(worst, stopping::share_of(entry, tolerances_));
        }
    }
    return worst;
}

stopping::Record Recorder::record(const Values &values,
                                  const Iterate &iterate,
                                  const Residuals &residuals,
                                  Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "record");
    place(values, iterate.x);
    blocks_.select(iterate.x, iterate.s, u_);
    blocks_.gaps(u_, iterate.w, 0.0, gaps_);
    blocks_.multiply_transposed(iterate.w, net_.x, net_.s);
    const stopping::Gaps gaps = gaps_of(net_, iterate.lambda);
    return {.bounds = bounds_,
            .rows = rows_,
            .stationarity = stationarity_of(residuals.dual),
            .complementarity = linalg::infinity_norm(gaps_),
            .charge = charge(),
            .gap = gaps.inside.total,
            .missed = gaps.missed,
            .pairs = blocks_.size(),
            .ray = linear_ ? std::optional(ray_of(values, iterate)) : std::nullopt,
            .scales = {.gradient = linalg::infinity_norm(values.gradient),
                       .multipliers =
                           stopping::Multipliers{.rows = iterate.lambda, .bounds = iterate.w},
                       .objective = values.objective,
                       .restoration = values.restoration},
            .iteration = std::nullopt,
            .deadline = nullptr};
}

}
