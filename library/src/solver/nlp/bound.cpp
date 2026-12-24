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
#include "ipm/form/problem.hpp"
#include "linalg/vector/norm.hpp"
#include "model/model.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/build/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/magnitude.hpp"
#include "solver/nlp/point.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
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

struct Spread
{
    Real least;
    Real most;
};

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
    return {.least = residual - error, .most = residual + error};
}

bool escapes(const Spread &slope, Real lower, Real upper) noexcept
{
    const bool falls = slope.most > 0.0 && !bounded(lower);
    const bool rises = slope.least < 0.0 && !bounded(upper);
    return falls || rises;
}

Real target_of(Real error, Real lower) noexcept
{
    return bounded(lower) ? kMargin * error : -kMargin * error;
}

Real descent_of(const Spread &slope, Real below, Real above) noexcept
{
    const Real left = slope.most > 0.0 ? slope.most * below : 0.0;
    const Real right = slope.least < 0.0 ? slope.least * above : 0.0;
    return (std::min)(left, right);
}

bool outranks(const Estimate &found, const Estimate &best) noexcept
{
    const bool proves = found.proved && std::isfinite(found.value);
    return proves && (!best.proved || found.value > best.value);
}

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
      none_(multipliers_.size()), values_(multipliers_.size()), slopes_(box_.lower.size())
{
    check_length("proofs", proved_.rows.size(), sides_.lower.size());
    widen(problem.row_bounds(), region_, tolerances_, sides_);
}

Estimate Bound::estimate(const Node &node, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    if (region_ == Region::Accepted)
    {
        restore(node.rows);
    }
    Estimate best = least(multipliers_);
    if (region_ == Region::Exact && provable() && partial(node.rows))
    {
        const Estimate alone = least(none_);
        best = outranks(alone, best) ? alone : best;
    }
    best.value *= problem_.sense();
    return best;
}

bool Bound::infeasible(const Node &node, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    const Estimate found = dual({.objective = 0.0, .rows = multipliers_});
    return found.proved && found.dropped.columns == 0 && found.value > 0.0;
}

std::optional<Openings> Bound::openings(const Node &node, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, kSolver, kBound);
    place(node);
    const Weights weights{.objective = 0.0, .rows = multipliers_};
    const std::span<const Real> residual = lagrangian_.weighted(x_, weights);
    if (!all_finite(residual))
    {
        return std::nullopt;
    }
    static_cast<void>(magnitude_.of(weights, x_, slopes_));
    std::vector<Opening> columns;
    for (std::size_t j = 0; j < slopes_.size(); ++j)
    {
        const Real error = slopes_[j].error();
        const Real lower = box_.lower[j];
        const Real upper = box_.upper[j];
        if (!escapes(around(residual[j], error), lower, upper))
        {
            continue;
        }
        const bool closable = bounded(lower) || bounded(upper);
        const Real excess = residual[j] - target_of(error, lower);
        if (!closable || !std::isfinite(excess))
        {
            return std::nullopt;
        }
        columns.push_back({.column = to_index(j), .excess = excess});
    }
    return Openings{
        .rows = multipliers_,
        .pattern = problem_.jacobian_pattern(),
        .jacobian = lagrangian_.jacobian(),
        .columns = std::move(columns),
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
        multipliers_[i] = fits(i, y) && magnitude_.covers(i) ? y : 0.0;
    }
    problem_.rows(x_, values_);
}

bool Bound::fits(std::size_t row, Real y) const noexcept
{
    const relax::Sides proved = proved_.rows[row];
    const bool lower = y > 0.0 && proved.lower && bounded(sides_.lower[row]);
    const bool upper = y < 0.0 && proved.upper && bounded(sides_.upper[row]);
    return lower || upper;
}

void Bound::restore(std::span<const Real> rows) noexcept
{
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        multipliers_[i] = fits(i, rows[i]) ? rows[i] : 0.0;
    }
}

Real Bound::side(std::size_t row) const noexcept
{
    const Real y = multipliers_[row];
    return y * (y > 0.0 ? sides_.lower[row] : sides_.upper[row]);
}

bool Bound::provable() const noexcept
{
    return proved_.objective && magnitude_.covers({.objective = 1.0, .rows = none_});
}

bool Bound::partial(std::span<const Real> rows) const noexcept
{
    bool kept = false;
    bool dropped = false;
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        const bool zero = is_zero(multipliers_[i]);
        kept = kept || !zero;
        dropped = dropped || (zero && !is_zero(rows[i]));
    }
    return kept && dropped;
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

Real Bound::lagrangian(const Weights &weights, Products &charge)
{
    Real value = 0.0;
    if (!is_zero(weights.objective))
    {
        value = weights.objective * problem_.objective(x_);
    }
    for (std::size_t i = 0; i < sides_.lower.size(); ++i)
    {
        const Real y = weights.rows[i];
        if (is_zero(y))
        {
            continue;
        }
        const Real at_side = side(i);
        value += at_side - y * values_[i];
        charge.add(at_side);
    }
    return value;
}

Estimate Bound::dual(const Weights &weights)
{
    const std::span<const Real> residual = lagrangian_.weighted(x_, weights);
    if (!all_finite(residual))
    {
        return {.value = -kInfinity, .proved = true, .dropped = {}};
    }
    Products charge = magnitude_.of(weights, x_, slopes_);
    Real value = lagrangian(weights, charge);
    Dropped dropped;
    for (std::size_t j = 0; j < slopes_.size(); ++j)
    {
        const Spread slope = around(residual[j], slopes_[j].error());
        const Real lower = box_.lower[j];
        const Real upper = box_.upper[j];
        if (escapes(slope, lower, upper))
        {
            dropped.residual = (std::max)(dropped.residual, std::abs(residual[j]));
            ++dropped.columns;
            continue;
        }
        const Real descent = descent_of(slope, lower - x_[j], upper - x_[j]);
        value += descent;
        charge.add(descent);
    }
    value -= charge.error();
    return {.value = std::isfinite(value) ? value : -kInfinity,
            .proved = magnitude_.covers(weights),
            .dropped = dropped};
}

}
