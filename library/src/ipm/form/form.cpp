#include "ipm/form/form.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/form/relaxation.hpp"
#include "ipm/form/slices.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::Internal, "interior point problem", reason);
}

void check_bounds(const Bounds &bounds, Index count, std::string_view family)
{
    const std::size_t size = to_size(count);
    if (bounds.lower.size() != size || bounds.upper.size() != size || bounds.own.size() != size)
    {
        refuse(std::string(family) + " bounds do not match the count " + text_of(count));
    }
}

void check_multipliers(std::span<const Real> starts, Index count, std::string_view family)
{
    if (!starts.empty() && starts.size() != to_size(count))
    {
        refuse(std::string(family) + " multiplier starts do not match the count " + text_of(count));
    }
}

void check_cones(const Problem &problem)
{
    const std::span<const Conic> cones = problem.cones();
    for (std::size_t k = 0; k < cones.size(); ++k)
    {
        const std::string fault = cone_fault(cones[k], problem);
        if (!fault.empty())
        {
            refuse("cone " + text_of(k) + ": " + fault);
        }
    }
}

void check(const Problem &problem)
{
    const Shape shape = problem.shape();
    if (shape.variables < 0 || shape.rows < 0)
    {
        refuse("a count is negative");
    }
    check_bounds(problem.variable_bounds(), shape.variables, "variable");
    check_bounds(problem.row_bounds(), shape.rows, "row");
    const MultiplierStarts starts = problem.multiplier_starts();
    check_multipliers(starts.rows, shape.rows, "row");
    check_multipliers(starts.variables, shape.variables, "variable");
    const linalg::Columns &jacobian = problem.jacobian_pattern();
    if (jacobian.height() != shape.rows || jacobian.width() != shape.variables)
    {
        refuse("the Jacobian pattern does not match the counts");
    }
    if (problem.hessian_pattern().size() != shape.variables)
    {
        refuse("the Hessian pattern does not match the variable count");
    }
    check_cones(problem);
}

Records records_of(const Bounds &bounds)
{
    return {.box = {.lower = {bounds.lower.begin(), bounds.lower.end()},
                    .upper = {bounds.upper.begin(), bounds.upper.end()}},
            .own = {bounds.own.begin(), bounds.own.end()},
            .extents = std::vector<Extent>(bounds.own.size())};
}

Records variables_of(const Problem &problem)
{
    const Bounds bounds = problem.variable_bounds();
    Records records = records_of(bounds);
    std::ranges::copy(problem.extents(bounds), records.extents.begin());
    return records;
}

std::vector<Real> resolved(std::span<const Real> starts, Index count)
{
    std::vector<Real> multipliers(starts.begin(), starts.end());
    multipliers.resize(to_size(count), 0.0);
    return multipliers;
}

Multipliers multipliers_of(const Problem &problem)
{
    const MultiplierStarts starts = problem.multiplier_starts();
    const Shape shape = problem.shape();
    return {.rows = resolved(starts.rows, shape.rows),
            .variables = resolved(starts.variables, shape.variables)};
}

struct Move
{
    const Tolerances &tolerances;
    Real share;
};

Box relaxed_box(const Records &records, const Subset &subset, const Move &move)
{
    Box box;
    for (const Index i : subset.members)
    {
        const std::size_t at = to_size(i);
        const Band own = records.own[at];
        const Extent extent = records.extents[at];
        const Real lower = relaxed_lower(records.box.lower[at], own, move.tolerances, move.share);
        const Real upper = relaxed_upper(records.box.upper[at], own, move.tolerances, move.share);
        box.lower.push_back((std::max)(lower, extent.lower));
        box.upper.push_back((std::min)(upper, extent.upper));
    }
    return box;
}

Box edges_of(const Records &records, const Subset &subset)
{
    Box edges;
    for (const Index i : subset.members)
    {
        edges.lower.push_back(records.extents[to_size(i)].lower);
        edges.upper.push_back(records.extents[to_size(i)].upper);
    }
    return edges;
}

Relaxed relaxed_of(const Original &original, const Layout &layout, const Move &move)
{
    return {.x = relaxed_box(original.variables, layout.variables, move),
            .s = relaxed_box(original.rows, layout.rows, move),
            .edges = edges_of(original.variables, layout.variables),
            .targets = original.rows.box.lower};
}

Subset spread_rows(const Records &rows, const Move &move)
{
    Subset every;
    every.members.resize(rows.own.size());
    std::iota(every.members.begin(), every.members.end(), Index{0});
    const Box box = relaxed_box(rows, every, move);
    return subset_of({.lower = box.lower, .upper = box.upper, .own = rows.own});
}

std::vector<Index> finite_of(std::span<const Real> bounds)
{
    std::vector<Index> finite;
    for (std::size_t k = 0; k < bounds.size(); ++k)
    {
        if (bounded(bounds[k]))
        {
            finite.push_back(to_index(k));
        }
    }
    return finite;
}

Indices indices_of(const Box &box)
{
    return {.lower = finite_of(box.lower), .upper = finite_of(box.upper)};
}

struct Reached
{
    Real value = 0.0;
    std::size_t own = 0;
    std::size_t held = 0;
};

bool loosen_box(Box &held,
                const Records &records,
                const Reached &reached,
                const Tolerances &tolerances) noexcept
{
    const Band own = records.own[reached.own];
    const Extent extent = records.extents[reached.own];
    const Miss lower{.value = reached.value,
                     .bound = records.box.lower[reached.own],
                     .own = own,
                     .extent = extent};
    const Miss upper{.value = reached.value,
                     .bound = records.box.upper[reached.own],
                     .own = own,
                     .extent = extent};
    const bool below = loosen_lower(held.lower[reached.held], lower, tolerances);
    const bool above = loosen_upper(held.upper[reached.held], upper, tolerances);
    return below || above;
}

Real settled(Real value, Real lower, Real upper) noexcept
{
    return value > lower && value < upper ? value : 0.5 * (lower + upper);
}

bool tighten_box(Box &held,
                 const Records &records,
                 std::span<const Index> members,
                 std::span<const Real> multipliers,
                 Real absorbed,
                 std::span<Real> values) noexcept
{
    bool moved = false;
    for (std::size_t k = 0; k < values.size(); ++k)
    {
        const std::size_t own = to_size(members[k]);
        const Real y = multipliers[k];
        const Real up = tighten_lower(held.lower[k], records.box.lower[own], y, absorbed);
        const Real down = tighten_upper(held.upper[k], records.box.upper[own], y, absorbed);
        if (up > 0.0 || down > 0.0)
        {
            values[k] = settled(values[k] + 2.0 * (up - down), held.lower[k], held.upper[k]);
            moved = true;
        }
    }
    return moved;
}

void scatter(std::span<const Index> at, std::span<const Real> from, std::span<Real> to) noexcept
{
    std::ranges::fill(to, 0.0);
    for (std::size_t k = 0; k < at.size(); ++k)
    {
        to[to_size(at[k])] = from[k];
    }
}

}

Form Form::build(Problem &problem, const Lookup &lookup, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "form");
    check(problem);
    return Form(problem, layout_of(problem), kRelaxation, lookup);
}

Form Form::build(Problem &elastic, const Form &outer, const Lookup &lookup, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "form");
    check(elastic);
    const Subset variables = subset_of(elastic.variable_bounds());
    return Form(elastic, {.variables = variables, .rows = outer.layout_.rows}, kRelaxation, lookup);
}

Form Form::spread(Real share, const Lookup &lookup) const
{
    const Tolerances tolerances(lookup);
    const Subset rows = spread_rows(original_.rows, {.tolerances = tolerances, .share = share});
    return Form(problem_, {.variables = layout_.variables, .rows = rows}, share, lookup);
}

Form::Form(Problem &problem, Layout layout, Real share, const Lookup &lookup)
    : problem_(problem), original_{.variables = variables_of(problem),
                                   .rows = records_of(problem.row_bounds()),
                                   .multipliers = multipliers_of(problem)},
      layout_(std::move(layout)),
      relaxed_(relaxed_of(original_, layout_, {.tolerances = Tolerances(lookup), .share = share})),
      finite_{.x = indices_of(relaxed_.x), .s = indices_of(relaxed_.s)},
      slices_(slices_of(problem.cones(), layout_)),
      jacobian_(reduce_jacobian(problem.jacobian_pattern(), layout_.variables)),
      hessian_(reduce_hessian(problem.hessian_pattern(), layout_.variables)),
      work_{.x = std::vector<Real>(original_.variables.own.size()),
            .gradient = std::vector<Real>(original_.variables.own.size()),
            .jacobian = std::vector<Real>(to_size(problem.jacobian_pattern().entries())),
            .hessian =
                std::vector<Real>(hessian_ ? to_size(problem.hessian_pattern().entries()) : 0)}
{
    publish();
}

void Form::publish() noexcept
{
    const Box &own = original_.variables.box;
    ipm::expand(layout_.variables, relaxed_.x.lower, own.lower, work_.x);
    ipm::expand(layout_.variables, relaxed_.x.upper, own.upper, work_.gradient);
    problem_.follow({.lower = work_.x, .upper = work_.gradient, .own = original_.variables.own});
}

Counts Form::counts() const noexcept
{
    return {.variables = to_index(layout_.variables.members.size()),
            .rows = to_index(original_.rows.own.size()),
            .slacks = to_index(layout_.rows.members.size())};
}

const Layout &Form::layout() const noexcept
{
    return layout_;
}

const Original &Form::original() const noexcept
{
    return original_;
}

const Relaxed &Form::relaxed() const noexcept
{
    return relaxed_;
}

const Finite &Form::finite() const noexcept
{
    return finite_;
}

std::span<const Slice> Form::slices() const noexcept
{
    return slices_;
}

const linalg::Columns &Form::jacobian_pattern() const noexcept
{
    return jacobian_.pattern;
}

const linalg::Pattern &Form::hessian_pattern() const noexcept
{
    return hessian_ ? hessian_->pattern : problem_.hessian_pattern();
}

Values Form::values() const
{
    return {.objective = 0.0,
            .gradient = std::vector<Real>(to_size(counts().variables)),
            .rows = std::vector<Real>(to_size(counts().rows)),
            .jacobian = std::vector<Real>(jacobian_.positions.size()),
            .restoration = std::nullopt};
}

void Form::expand(std::span<const Real> x, std::span<Real> full) const noexcept
{
    ipm::expand(layout_.variables, x, original_.variables.box.lower, full);
}

void Form::evaluate(std::span<const Real> x, Values &values, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "evaluate");
    expand(x, work_.x);
    values.objective = problem_.objective(work_.x);
    problem_.gradient(work_.x, work_.gradient);
    gather<Index>(layout_.variables.members, work_.gradient, values.gradient);
    problem_.rows(work_.x, values.rows);
    problem_.jacobian(work_.x, work_.jacobian);
    gather<Offset>(jacobian_.positions, work_.jacobian, values.jacobian);
    values.restoration = problem_.restoration_scale(work_.jacobian);
}

void Form::values_at(std::span<const Real> x, Values &values, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "evaluate");
    values.objective = trial_at(x, values.rows);
}

bool Form::linear() const
{
    return problem_.linear();
}

bool Form::affine() const
{
    return problem_.affine();
}

bool Form::loosen(std::span<const Real> x,
                  std::span<const Real> rows,
                  std::span<Real> s,
                  const Tolerances &tolerances) noexcept
{
    const bool variables = loosen_variables(x, tolerances);
    return loosen_rows(rows, s, tolerances) || variables;
}

bool Form::loosen_variables(std::span<const Real> x, const Tolerances &tolerances) noexcept
{
    bool moved = false;
    for (std::size_t k = 0; k < x.size(); ++k)
    {
        const std::size_t own = to_size(layout_.variables.members[k]);
        const Reached reached{.value = x[k], .own = own, .held = k};
        moved = loosen_box(relaxed_.x, original_.variables, reached, tolerances) || moved;
    }
    if (moved)
    {
        publish();
    }
    return moved;
}

bool Form::loosen_rows(std::span<const Real> rows,
                       std::span<Real> s,
                       const Tolerances &tolerances) noexcept
{
    const Records &records = original_.rows;
    bool moved = false;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Index slot = layout_.rows.slots[i];
        if (slot == kNone)
        {
            const Miss miss{.value = rows[i], .bound = records.box.lower[i], .own = records.own[i]};
            moved = loosen_target(relaxed_.targets[i], miss, tolerances) || moved;
            continue;
        }
        const Reached reached{.value = rows[i], .own = i, .held = to_size(slot)};
        if (loosen_box(relaxed_.s, records, reached, tolerances))
        {
            s[reached.held] = rows[i];
            moved = true;
        }
    }
    return moved;
}

bool Form::tighten(std::span<Real> x, std::span<Real> s, const Pressure &pressure) noexcept
{
    const bool variables = tighten_box(relaxed_.x,
                                       original_.variables,
                                       layout_.variables.members,
                                       pressure.x,
                                       pressure.absorbed,
                                       x);
    const bool rows = tighten_box(relaxed_.s,
                                  original_.rows,
                                  layout_.rows.members,
                                  pressure.s,
                                  pressure.absorbed,
                                  s);
    const bool targets = tighten_targets(pressure);
    if (variables)
    {
        publish();
    }
    return variables || rows || targets;
}

bool Form::tighten_targets(const Pressure &pressure) noexcept
{
    bool moved = false;
    for (std::size_t i = 0; i < relaxed_.targets.size(); ++i)
    {
        if (layout_.rows.slots[i] == kNone)
        {
            const Real bound = original_.rows.box.lower[i];
            const Real price = pressure.lambda[i];
            moved = tighten_target(relaxed_.targets[i], bound, price, pressure.absorbed) || moved;
        }
    }
    return moved;
}

void Form::adopt(const Form &outer)
{
    std::ranges::copy(outer.relaxed_.x.lower, relaxed_.x.lower.begin());
    std::ranges::copy(outer.relaxed_.x.upper, relaxed_.x.upper.begin());
    relaxed_.s = outer.relaxed_.s;
    relaxed_.targets = outer.relaxed_.targets;
    publish();
}

void Form::reset(const Lookup &lookup)
{
    relaxed_ =
        relaxed_of(original_, layout_, {.tolerances = Tolerances(lookup), .share = kRelaxation});
    publish();
}

bool Form::weighted() const
{
    return problem_.weighted();
}

bool Form::reweight(const Standing &standing, std::span<const Real> x)
{
    expand(x, work_.x);
    scatter(layout_.variables.members, standing.slopes, work_.gradient);
    Standing original = standing;
    original.slopes = work_.gradient;
    return problem_.reweight(original, work_.x);
}

Real Form::trial_at(std::span<const Real> x, std::span<Real> rows)
{
    expand(x, work_.x);
    return problem_.trial(work_.x, rows);
}

void Form::rows_at(std::span<const Real> x, std::span<Real> rows)
{
    expand(x, work_.x);
    problem_.rows(work_.x, rows);
}

void Form::rows(std::span<const Real> x, std::span<Real> rows, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "evaluate");
    rows_at(x, rows);
}

void Form::jacobian_at(std::span<const Real> x, std::span<Real> values)
{
    expand(x, work_.x);
    problem_.jacobian(work_.x, work_.jacobian);
    gather<Offset>(jacobian_.positions, work_.jacobian, values);
}

void Form::hessian(std::span<const Real> x,
                   Real weight,
                   std::span<const Real> weights,
                   std::span<Real> values,
                   Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "lagrangian");
    hessian_at(x, weight, weights, values);
}

void Form::hessian_at(std::span<const Real> x,
                      Real weight,
                      std::span<const Real> weights,
                      std::span<Real> values)
{
    expand(x, work_.x);
    if (!hessian_)
    {
        problem_.hessian(work_.x, weight, weights, values);
        return;
    }
    problem_.hessian(work_.x, weight, weights, work_.hessian);
    gather<Offset>(hessian_->positions, work_.hessian, values);
}

}
