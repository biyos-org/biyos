#include "ipm/form/residuals.hpp"

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/gaps.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/vector/norm.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

using stopping::Entry;

namespace
{

struct Gap
{
    Side side;
    std::span<Real> out;
};

using Gaps = std::array<Gap, 4>;

Parts parts_of(Counts counts)
{
    return {.x = std::vector<Real>(to_size(counts.variables)),
            .s = std::vector<Real>(to_size(counts.slacks))};
}

void add_bounds(const Indices &finite,
                std::span<const Real> lower,
                std::span<const Real> upper,
                std::span<Real> out) noexcept
{
    for (const Index k : finite.lower)
    {
        out[to_size(k)] -= lower[to_size(k)];
    }
    for (const Index k : finite.upper)
    {
        out[to_size(k)] += upper[to_size(k)];
    }
}

void dual_x(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out)
{
    linalg::multiply_transposed(form.jacobian_pattern(), values.jacobian, iterate.lambda, out);
    for (std::size_t j = 0; j < out.size(); ++j)
    {
        out[j] = values.gradient[j] - out[j];
    }
    add_bounds(form.finite().x, iterate.zl, iterate.zu, out);
}

void dual_s(const Form &form, const Iterate &iterate, std::span<Real> out)
{
    const std::span<const Index> members = form.layout().rows.members;
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        out[k] = iterate.lambda[to_size(members[k])];
    }
    add_bounds(form.finite().s, iterate.vl, iterate.vu, out);
}

void primal(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out)
{
    expand(form.layout().rows, iterate.s, form.original().rows.box.lower, out);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = values.rows[i] - out[i];
    }
}

Gaps gaps_of(const Form &form, const Iterate &iterate, Parts &lower, Parts &upper) noexcept
{
    const Relaxed &relaxed = form.relaxed();
    const Finite &finite = form.finite();
    return {{{{iterate.x, relaxed.x.lower, iterate.zl, finite.x.lower, 1.0}, lower.x},
             {{iterate.x, relaxed.x.upper, iterate.zu, finite.x.upper, -1.0}, upper.x},
             {{iterate.s, relaxed.s.lower, iterate.vl, finite.s.lower, 1.0}, lower.s},
             {{iterate.s, relaxed.s.upper, iterate.vu, finite.s.upper, -1.0}, upper.s}}};
}

void complement(const Gaps &table, Real mu) noexcept
{
    for (const Gap &gap : table)
    {
        gaps(gap.side, mu, gap.out);
    }
}

std::vector<Entry> entries_of(const Records &records)
{
    std::vector<Entry> entries;
    entries.reserve(records.own.size());
    for (std::size_t i = 0; i < records.own.size(); ++i)
    {
        entries.push_back({.value = 0.0,
                           .lower = records.box.lower[i],
                           .upper = records.box.upper[i],
                           .own = records.own[i]});
    }
    return entries;
}

Real largest(const Gaps &table) noexcept
{
    std::array<Real, 4> norms{};
    for (std::size_t k = 0; k < table.size(); ++k)
    {
        norms[k] = linalg::infinity_norm(table[k].out);
    }
    return linalg::infinity_norm(norms);
}

void bound_multipliers(const Gaps &table, std::vector<Real> &out)
{
    out.clear();
    for (const Gap &gap : table)
    {
        for (const Index k : gap.side.finite)
        {
            out.push_back(gap.side.multiplier[to_size(k)]);
        }
    }
}

}

Residuals::Residuals(Counts counts)
    : dual(parts_of(counts)), primal(to_size(counts.rows)), lower(parts_of(counts)),
      upper(parts_of(counts))
{
}

void measure(const Form &form,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "residuals");
    dual_x(form, values, iterate, residuals.dual.x);
    dual_s(form, iterate, residuals.dual.s);
    primal(form, values, iterate, residuals.primal);
    complement(gaps_of(form, iterate, residuals.lower, residuals.upper), mu);
}

Recorder::Recorder(const Form &form)
    : form_(form), x_(form.original().variables.own.size()), lower_(parts_of(form.counts())),
      upper_(parts_of(form.counts())), bounds_(entries_of(form.original().variables)),
      rows_(entries_of(form.original().rows))
{
    const Counts counts = form.counts();
    multipliers_.reserve(2 * to_size(counts.variables + counts.slacks));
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
    const Gaps table = gaps_of(form_, iterate, lower_, upper_);
    complement(table, 0.0);
    bound_multipliers(table, multipliers_);
    const std::array<Real, 2> duals{linalg::infinity_norm(residuals.dual.x),
                                    linalg::infinity_norm(residuals.dual.s)};
    return {.bounds = bounds_,
            .rows = rows_,
            .stationarity = linalg::infinity_norm(duals),
            .complementarity = largest(table),
            .scales = {.gradient = linalg::infinity_norm(values.gradient),
                       .multipliers =
                           stopping::Multipliers{.rows = iterate.lambda, .bounds = multipliers_}},
            .iteration = std::nullopt,
            .deadline = nullptr};
}

}
