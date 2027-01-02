#include "solver/nlp/bound.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/text/name.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/vector/norm.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/enclosures.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/magnitude.hpp"
#include "solver/nlp/point.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

constexpr StaticName kBound = "bound";
constexpr Real kMargin = 2.0;
constexpr Interval kNone{0.0, 0.0};

void check_length(std::string_view what, std::size_t length, std::size_t least)
{
    if (length >= least)
    {
        return;
    }
    const std::string found = std::string(what) + " of length " + text_of(length);
    const std::string message = found + " where " + text_of(least) + " are needed";
    throw Error(ErrorKind::Internal, std::string(kBound.text()), message);
}

std::size_t length_of(const ipm::Bounds &bounds) noexcept
{
    return (std::min)({bounds.lower.size(), bounds.upper.size(), bounds.own.size()});
}

Records sized(std::size_t size)
{
    return {.lower = std::vector<Real>(size), .upper = std::vector<Real>(size), .own = {}};
}

ipm::Bounds bounds_of(const Records &records) noexcept
{
    return {.lower = records.lower, .upper = records.upper, .own = records.own};
}

Tolerances::Range range_in(Region region,
                           const Tolerances &tolerances,
                           Real lower,
                           Real upper,
                           Band own) noexcept
{
    switch (region)
    {
    case Region::Accepted:
        return tolerances.accepted(lower, upper, own);
    case Region::Exact:
        break;
    }
    return {.lower = lower, .upper = upper};
}

void widen(const ipm::Bounds &given, Region region, const Tolerances &tolerances, Records &widened)
{
    for (std::size_t k = 0; k < widened.lower.size(); ++k)
    {
        const auto [lower, upper] =
            range_in(region, tolerances, given.lower[k], given.upper[k], given.own[k]);
        widened.lower[k] = lower;
        widened.upper[k] = upper;
    }
}

Spread around(Real residual, Real error) noexcept
{
    return {.least = residual - error, .middle = residual, .most = residual + error};
}

Spread widened(const Spread &slope, Interval part) noexcept
{
    if (is_zero_point(part))
    {
        return slope;
    }
    const Interval whole = Interval(slope.least, slope.most) + part;
    return {.least = whole.lower(),
            .middle = slope.middle + std::midpoint(part.lower(), part.upper()),
            .most = whole.upper()};
}

bool escapes(const Spread &slope, Real lower, Real upper) noexcept
{
    const bool falls = slope.most > 0.0 && !bounded(lower);
    const bool rises = slope.least < 0.0 && !bounded(upper);
    return falls || rises;
}

Real excess_of(const Spread &slope, Real lower) noexcept
{
    const Real error = (std::max)(slope.most - slope.middle, slope.middle - slope.least);
    return bounded(lower) ? (std::min)(slope.middle - kMargin * error, 0.0)
                          : (std::max)(slope.middle + kMargin * error, 0.0);
}

Real descent_of(const Spread &slope, Real below, Real above) noexcept
{
    const Real left = slope.most > 0.0 ? slope.most * below : 0.0;
    const Real right = slope.least < 0.0 ? slope.least * above : 0.0;
    return (std::min)(left, right);
}

bool conclusive(const Estimate &found) noexcept
{
    return found.proved && std::isfinite(found.value);
}

Estimate better(const Estimate &found, const Estimate &best) noexcept
{
    return conclusive(found) && (!best.proved || found.value > best.value) ? found : best;
}

}

bool infeasible(Real support) noexcept
{
    return support > 0.0;
}

Bound::Bound(Problem &problem,
             const Model &model,
             const Lookup &lookup,
             Proved proved,
             Region region)
    : problem_(problem), magnitude_(model, problem.functions()), tolerances_(lookup),
      proved_(proved), region_(region), sides_(sized(to_size(model.n_constraints()))),
      box_(sized(to_size(model.n_variables()))), lagrangian_(problem),
      x_(to_size(problem.shape().variables)), multipliers_(to_size(problem.shape().rows)),
      covered_(multipliers_.size()), kept_(multipliers_.size()), none_(multipliers_.size()),
      values_(multipliers_.size()), slopes_(box_.lower.size()), spreads_(box_.lower.size())
{
    check_length("proofs", proved_.rows.size(), sides_.lower.size());
    widen(problem.row_bounds(), region_, tolerances_, sides_);
    const std::vector<Real> every(multipliers_.size(), 1.0);
    if (!magnitude_.covers({.objective = 1.0, .rows = every}))
    {
        enclosures_.emplace(model, tolerances_);
        parts_.reserve(multipliers_.size() + 1);
    }
}

Estimate Bound::estimate(const Node &node, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    Estimate best = least(multipliers_);
    const bool retried = region_ == Region::Exact && proved_.objective;
    if (retried && mixed())
    {
        best = better(least(covered_), best);
    }
    if (retried && priced() && (partial(node.rows) || !conclusive(best)))
    {
        best = better(least(none_), best);
    }
    best.value *= problem_.sense();
    best.dropped.rows = unproved(node.rows);
    return best;
}

std::optional<Refutation> Bound::refutation(const Node &node, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    const std::optional<Refutation> found = refuted(multipliers_);
    return found || !mixed() ? found : refuted(covered_);
}

std::optional<Refutation> Bound::refuted(std::span<const Real> rows)
{
    const Estimate found = dual({.objective = 0.0, .rows = rows});
    if (!found.proved || found.dropped.columns > 0 || !infeasible(found.value))
    {
        return std::nullopt;
    }
    return Refutation{.support = found.value, .rows = rows};
}

std::optional<Openings> Bound::openings(const Node &node,
                                        Real objective,
                                        std::span<const Opening> held,
                                        Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    const Estimate found = dual({.objective = objective, .rows = covered_});
    if (!found.proved || !std::isfinite(found.value))
    {
        return std::nullopt;
    }
    std::vector<Opening> columns;
    for (std::size_t j = 0; j < spreads_.size(); ++j)
    {
        const Real lower = box_.lower[j];
        const Real upper = box_.upper[j];
        const Index column = to_index(j);
        const bool open = escapes(spreads_[j], lower, upper);
        if (!open && !std::ranges::binary_search(held, column, {}, &Opening::column))
        {
            continue;
        }
        const bool closable = bounded(lower) || bounded(upper);
        const Real excess = excess_of(spreads_[j], lower);
        if (!closable || !std::isfinite(excess))
        {
            return std::nullopt;
        }
        columns.push_back({.column = column, .excess = excess});
    }
    return Openings{
        .rows = covered_,
        .pattern = problem_.jacobian_pattern(),
        .jacobian = lagrangian_.jacobian(),
        .columns = std::move(columns),
        .value = found.value,
        .open = found.dropped.columns,
    };
}

void Bound::place(const Node &node)
{
    const std::size_t columns = box_.lower.size();
    check_length("box", length_of(node.box), columns);
    check_length("point", node.x.size(), columns);
    check_length("multipliers", node.rows.size(), sides_.lower.size());
    widen(node.box, region_, tolerances_, box_);
    const std::span<Real> x = std::span(x_).first(columns);
    std::ranges::copy(node.x.first(x.size()), x.begin());
    clamp_into(bounds_of(box_), x);
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        const Real y = node.rows[i];
        multipliers_[i] = fits(i, y) && proves(i, y) ? y : 0.0;
        covered_[i] = magnitude_.covers(i) ? multipliers_[i] : 0.0;
    }
    problem_.rows(x_, values_);
    if (enclosures_)
    {
        enclosures_->place(bounds_of(box_), x);
    }
}

bool Bound::fits(std::size_t row, Real y) const noexcept
{
    const bool lower = y > 0.0 && bounded(sides_.lower[row]);
    const bool upper = y < 0.0 && bounded(sides_.upper[row]);
    return lower || upper;
}

bool Bound::proves(std::size_t row, Real y) const noexcept
{
    const relax::Sides proved = proved_.rows[row];
    return y > 0.0 ? proved.lower : proved.upper;
}

Index Bound::unproved(std::span<const Real> rows) const noexcept
{
    Index found = 0;
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        found += fits(i, rows[i]) && !proves(i, rows[i]) ? 1 : 0;
    }
    return found;
}

Real Bound::side(std::size_t row, Real y) const noexcept
{
    return y > 0.0 ? sides_.lower[row] : sides_.upper[row];
}

bool Bound::mixed() const noexcept
{
    return !magnitude_.covers({.objective = 0.0, .rows = multipliers_});
}

bool Bound::priced() const noexcept
{
    return !std::ranges::all_of(covered_, is_zero);
}

bool Bound::partial(std::span<const Real> rows) const noexcept
{
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        if (is_zero(covered_[i]) && !is_zero(rows[i]))
        {
            return true;
        }
    }
    return false;
}

Estimate Bound::least(std::span<const Real> rows)
{
    Estimate found = dual({.objective = 1.0, .rows = rows});
    const bool closed = found.dropped.columns == 0;
    if (!closed && !stationary(found.dropped.residual, rows))
    {
        found.value = -kInfinity;
    }
    const bool finite = std::isfinite(found.value);
    found.proved = !finite || (found.proved && proved_.objective && closed);
    return found;
}

bool Bound::stationary(Real residual, std::span<const Real> rows)
{
    const Real gradient = linalg::infinity_norm(lagrangian_.gradient(x_));
    const stopping::Record record = stopping::stationarity_record(residual, gradient, rows);
    return stopping::stationarity_of(record, tolerances_).verdict == stopping::Verdict::Passed;
}

Real Bound::lagrangian(const Split &split, Products &charge)
{
    Real value = 0.0;
    if (!is_zero(split.kept.objective))
    {
        value = split.kept.objective * problem_.objective(x_);
    }
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        const Real y = split.kept.rows[i];
        if (is_zero(y))
        {
            continue;
        }
        const Real at_side = y * side(i, y);
        value += at_side - y * values_[i];
        charge.add(at_side);
    }
    if (split.rest)
    {
        value += split.rest->least;
        charge.add(split.rest->least);
    }
    return value;
}

Bound::Split Bound::shares_of(const Weights &weights)
{
    if (!enclosures_ || magnitude_.covers(weights))
    {
        return {.kept = weights, .rest = std::nullopt};
    }
    const auto [objective, rows] = problem_.functions();
    Weights kept{.objective = weights.objective, .rows = kept_};
    parts_.clear();
    if (objective && !magnitude_.covers({.objective = weights.objective, .rows = none_}))
    {
        const Real weight = weights.objective * problem_.sense();
        parts_.push_back({.function = *objective, .weight = weight, .side = 0.0});
        kept.objective = 0.0;
    }
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Real y = weights.rows[i];
        const bool covered = is_zero(y) || magnitude_.covers(i);
        kept_[i] = covered ? y : 0.0;
        if (!covered)
        {
            parts_.push_back({.function = rows[i], .weight = -y, .side = side(i, y)});
        }
    }
    const std::optional<Enclosed> rest = enclosures_->of(parts_);
    return {.kept = rest ? kept : weights, .rest = rest};
}

Estimate Bound::dual(const Weights &weights)
{
    const Split split = shares_of(weights);
    const std::span<const Real> residual = lagrangian_.weighted(x_, split.kept);
    if (!all_finite(residual))
    {
        return {.value = -kInfinity, .proved = true, .dropped = {}};
    }
    Products charge = magnitude_.of(split.kept, x_, slopes_);
    Real value = lagrangian(split, charge);
    Dropped dropped;
    for (std::size_t j = 0; j < slopes_.size(); ++j)
    {
        const Interval added = split.rest ? split.rest->slopes[j] : kNone;
        spreads_[j] = widened(around(residual[j], slopes_[j].error()), added);
        const Spread &slope = spreads_[j];
        const Real lower = box_.lower[j];
        const Real upper = box_.upper[j];
        if (escapes(slope, lower, upper))
        {
            dropped.residual = (std::max)(dropped.residual, std::abs(slope.middle));
            ++dropped.columns;
            continue;
        }
        const Real descent = descent_of(slope, lower - x_[j], upper - x_[j]);
        value += descent;
        charge.add(descent);
    }
    value -= charge.error();
    return {.value = std::isfinite(value) ? value : -kInfinity,
            .proved = magnitude_.covers(split.kept),
            .dropped = dropped};
}

}
