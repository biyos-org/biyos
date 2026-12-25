#include "simplex/dual/loop.hpp"

#include "core/numeric/finite.hpp"
#include "core/options/options.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/vector/norm.hpp"
#include "simplex/basis/repair.hpp"
#include "simplex/dual/bland.hpp"
#include "simplex/dual/ray.hpp"
#include "simplex/form/column.hpp"
#include "simplex/progress.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace biyos::simplex::dual
{

using basis::Status;

namespace
{

constexpr Real kStart = 0.5;
constexpr Noisy kLowest{.value = std::numeric_limits<Real>::lowest(), .noise = 0.0};

}

Loop::Loop(Run &run, Roles roles)
    : run_(run), roles_(std::move(roles)), values_(run), rows_(run.form.m()), solves_(run.form),
      enclosure_(run.form), ray_(to_size(run.form.m()), 0.0),
      small_(run.tolerances.threshold<Option::PivotThresholdSmall>()),
      window_((std::max)(Index{1}, run.form.m()))
{
    roles_.pricing->reset(run.form.m());
    roles_.ratio->prepare(to_index(run.form.bounds.lower.size()));
}

End Loop::run(const Stage &stage, Rule rule)
{
    stage_ = &stage;
    end_.reset();
    status_ = TerminationStatus::NotSolved;
    values_.restore();
    rows_.clear();
    best_ = kLowest;
    steps_ = 0;
    frozen_ = false;
    refresh();
    highest_ = best_;
    frozen_ = rule == Rule::Least;
    while (!end_)
    {
        iterate();
    }
    return *end_;
}

bool Loop::close(const Stage &stage, Seating seating)
{
    stage_ = &stage;
    values_.restore();
    return recomputed(seating);
}

bool Loop::recedes()
{
    enclosure_.place(run_.basis, values_.state().point().x);
    return shown(&Loop::falling);
}

const Values &Loop::values() const noexcept
{
    return values_;
}

std::span<const Real> Loop::ray() const noexcept
{
    return ray_;
}

TerminationStatus Loop::status() const noexcept
{
    return status_;
}

void Loop::iterate()
{
    const std::optional<Index> position = pick();
    if (position)
    {
        leave(*position);
    }
    else if (stale_)
    {
        renew();
    }
    else
    {
        end_ = rows_.sum() > 0.0 ? End::Unsure : End::Solved;
    }
}

std::optional<Index> Loop::pick() const
{
    const std::span<const Real> excesses = rows_.excesses();
    return frozen_ ? bland::leaving(excesses, run_.basis.header())
                   : roles_.pricing->select(excesses);
}

void Loop::stop(TerminationStatus status) noexcept
{
    status_ = status;
    end_ = End::Stopped;
}

void Loop::leave(Index position)
{
    if (run_.deadline.reached())
    {
        stop(run_.deadline.termination());
        return;
    }
    if (!passed(solves_.row(run_.factor, position)))
    {
        return;
    }
    weigh(position);
    const Real error = values_.state().error(solves_.rho());
    if (!passed(std::isfinite(error) ? Next::Continue : Next::Reject))
    {
        return;
    }
    const Leaving leaving = leaving_at(position, error);
    if (!(leaving.slope > 0.0))
    {
        rows_.charge(position, error);
        return;
    }
    solves_.combine(run_.basis.header(), leaving.sign);
    if (!passed(all_finite(solves_.row()) ? Next::Continue : Next::Reject))
    {
        return;
    }
    const Step step = choose(leaving.slope);
    if (step.block)
    {
        pivot(leaving, step);
    }
    else
    {
        prove(leaving);
    }
}

Leaving Loop::leaving_at(Index position, Real error) const noexcept
{
    const Index variable = run_.basis.header()[to_size(position)];
    const Real lower = stage_->bounds.lower[to_size(variable)];
    const Real upper = stage_->bounds.upper[to_size(variable)];
    const bool above = values_.state().x(variable) > upper;
    return {.position = position,
            .variable = variable,
            .sign = above ? 1.0 : -1.0,
            .side = above && lower < upper ? Status::Upper : Status::Lower,
            .bound = above ? upper : lower,
            .slope = rows_.excesses()[to_size(position)] - error};
}

void Loop::weigh(Index position) noexcept
{
    const std::span<const Real> weights = roles_.pricing->weights();
    if (weighed_ || weights.empty())
    {
        return;
    }
    weighed_ = true;
    const Real norm = linalg::two_norm(solves_.rho());
    const Real ratio = norm * norm / weights[to_size(position)];
    run_.record.drift = (std::max)(run_.record.drift, ratio);
}

Step Loop::choose(Real slope)
{
    const std::span<const Real> d = values_.state().point().d;
    const std::span<const Real> direction = solves_.direction();
    const Limits limits = values_.limits();
    return frozen_ ? bland::entering(d, direction, limits, small_, slope)
                   : roles_.ratio->choose(d, direction, limits, slope);
}

void Loop::prove(const Leaving &leaving)
{
    if (stale_)
    {
        renew();
        return;
    }
    const std::span<const Real> rho = solves_.rho();
    std::ranges::transform(rho, ray_.begin(), [&](Real value) { return leaving.sign * value; });
    enclosure_.weigh(run_.basis, stage_->bounds, ray_, leaving.variable);
    if (shown(&Loop::blocked))
    {
        end_ = End::Blocked;
    }
    else if (stale_)
    {
        renew();
    }
    else if (!end_)
    {
        keep(leaving.position);
    }
}

bool Loop::blocked() const noexcept
{
    return proves(*stage_, enclosure_.entries());
}

bool Loop::falling() const noexcept
{
    return dual::recedes(run_.form, enclosure_.entries());
}

bool Loop::shown(Claim claim)
{
    if ((this->*claim)())
    {
        return true;
    }
    enclosure_.pin();
    return (this->*claim)() && enclosed() && (this->*claim)();
}

bool Loop::enclosed()
{
    const Next next = enclosure_.close(run_);
    if (next == Next::Repeat)
    {
        stale_ = true;
    }
    else if (!enclosure_.known() && run_.deadline.reached())
    {
        stop(run_.deadline.termination());
    }
    return next == Next::Continue && enclosure_.known();
}

void Loop::pivot(const Leaving &leaving, const Step &step)
{
    if (run_.record.iterations >= run_.limit)
    {
        stop(TerminationStatus::IterationLimit);
        return;
    }
    const Index entering = *step.block;
    if (!passed(solves_.column(run_.factor, entering)))
    {
        return;
    }
    if (stale_ && !values_.confirmed(entering, solves_.column()))
    {
        ++run_.record.doubts;
        renew();
        return;
    }
    const std::span<const Status> statuses = run_.basis.statuses();
    if (passed(solves_.flips(run_.factor, stage_->bounds, statuses, step.flips)) &&
        passed(roles_.pricing->needs_tau() ? solves_.tau(run_.factor) : Next::Continue))
    {
        exchange(leaving, step);
    }
}

void Loop::exchange(const Leaving &leaving, const Step &step)
{
    const Exchange change{.position = leaving.position,
                          .entering = *step.block,
                          .leaving = leaving.side};
    const Next next = run_.factor.replace(change, solves_.row()[to_size(change.entering)]);
    if (next == Next::Reject)
    {
        keep(leaving.position);
        return;
    }
    if (next == Next::Repeat)
    {
        passed(next);
        return;
    }
    move(leaving, step);
    if (next == Next::Refactor || steps_ >= window_ || !values_.state().finite())
    {
        renew();
    }
}

void Loop::move(const Leaving &leaving, const Step &step)
{
    const std::span<const Real> column = solves_.column();
    roles_.pricing->update({.position = leaving.position,
                            .column = column,
                            .row = solves_.row(),
                            .rho = solves_.rho(),
                            .tau = solves_.tau(),
                            .leaving = squared_norm(run_.form.columns, leaving.variable)});
    values_.move(stage_->bounds, leaving, step, solves_);
    if (!frozen_)
    {
        rows_.release(column, Tolerances::pivot_floor(small_, linalg::infinity_norm(column)));
    }
    rows_.measure(stage_->bounds, run_.basis.header(), values_.state().point().x);
    stale_ = true;
    ++steps_;
    ++run_.record.iterations;
    run_.record.opening += stage_->phase == 1 ? 1 : 0;
    run_.record.bland += frozen_ ? 1 : 0;
}

void Loop::keep(Index position) noexcept
{
    rows_.keep(position);
    ++run_.record.kept;
}

bool Loop::passed(Next next)
{
    if (next == Next::Continue)
    {
        return true;
    }
    stale_ = stale_ || next == Next::Repeat;
    if (stale_)
    {
        renew();
    }
    else
    {
        end_ = End::Trouble;
    }
    return false;
}

void Loop::renew()
{
    if (!frozen_)
    {
        values_.absorb();
    }
    refresh();
}

void Loop::refresh()
{
    const Index repairs = run_.record.repairs;
    const bool found = recomputed(frozen_ ? Seating::Keep : Seating::Shift);
    if (!found || (frozen_ && run_.record.repairs > repairs))
    {
        end_ = End::Trouble;
        return;
    }
    if (values_.dual().count > 0)
    {
        end_ = End::Lost;
        return;
    }
    rows_.uncharge();
    rows_.measure(stage_->bounds, run_.basis.header(), values_.state().point().x);
    const Noisy objective = values_.state().objective(*stage_);
    judge(objective);
    roles_.ratio->reset({.start = kStart, .steps = window_});
    weighed_ = false;
    report(objective.value);
}

bool Loop::recomputed(Seating seating)
{
    Next next = Next::Repeat;
    while (next == Next::Repeat)
    {
        refactor();
        next = values_.recompute(*stage_, seating);
        stale_ = next == Next::Repeat;
    }
    return next == Next::Continue;
}

void Loop::refactor()
{
    if (!stale_)
    {
        return;
    }
    const linalg::Deficiency deficiency = run_.factor.refactor(run_.basis, run_.timing);
    const std::span<const Real> x = values_.state().point().x;
    const std::vector<Swap> swaps = repair(run_.basis, deficiency, stage_->bounds, x);
    stale_ = false;
    if (swaps.empty())
    {
        return;
    }
    const auto dependent = [](const Swap &swap) { return swap.rejected != kVacant; };
    run_.record.repairs += std::ranges::any_of(swaps, dependent) ? 1 : 0;
    rows_.clear();
    for (const Swap &swap : swaps)
    {
        roles_.pricing->restart(swap.position);
    }
}

void Loop::judge(Noisy objective) noexcept
{
    if (std::isfinite(objective.value) && objective.value > best_.value)
    {
        best_ = objective;
    }
    if (steps_ < window_)
    {
        return;
    }
    frozen_ = frozen_ || !Tolerances::exceeds(best_, highest_);
    highest_ = best_;
    steps_ = 0;
}

void Loop::report(Real objective) noexcept
{
    announce(run_.timing.stream,
             {.iteration = run_.record.iterations,
              .phase = stage_->phase,
              .objective = objective,
              .primal = rows_.sum(),
              .dual = values_.dual().sum,
              .flips = run_.record.flips,
              .shifts = run_.record.shifts,
              .nonzeros = run_.factor.lu().counts().pass()});
}

}
