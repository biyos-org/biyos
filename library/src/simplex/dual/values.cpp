#include "simplex/dual/values.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "simplex/form/column.hpp"

#include <cmath>
#include <cstddef>

namespace biyos::simplex::dual
{

using basis::Status;

Values::Values(Run &run)
    : run_(run), costs_(run.form, run.tolerances), state_(run.form),
      sides_(to_index(run.form.bounds.lower.size()))
{
}

void Values::restore() noexcept
{
    costs_.restore();
}

void Values::absorb() noexcept
{
    for (const Index j : run_.basis.header())
    {
        if (std::isfinite(state_.d(j)))
        {
            correct(j);
        }
    }
}

Next Values::recompute(const Stage &stage, Seating seating)
{
    const Next priced = state_.price(costs_, run_.basis, run_.factor);
    if (priced != Next::Continue)
    {
        return priced;
    }
    seat(stage.bounds, seating);
    return state_.settle(stage, run_.basis, run_.factor);
}

bool Values::confirmed(Index entering, std::span<const Real> column) const noexcept
{
    const std::span<const Index> header = run_.basis.header();
    Sum sum;
    sum.add(costs_.cost(entering));
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        sum.add((state_.d(header[i]) - costs_.cost(header[i])) * column[i]);
    }
    const Noisy expected = sum.charged();
    const Real noise = expected.noise + state_.noise(costs_.cost(entering), entering);
    return std::abs(state_.d(entering) - expected.value) <= noise;
}

void Values::move(const Bounds &bounds,
                  const Leaving &leaving,
                  const Step &step,
                  const Solves &solves)
{
    const Index entering = *step.block;
    const std::span<const Index> header = run_.basis.header();
    const std::span<const Real> column = solves.column();
    state_.slide(solves.direction(), solves.rho(), step.length);
    state_.charge(leaving.variable, state_.d(leaving.variable) - leaving.sign * step.length);
    flip(bounds, step.flips, solves);
    const Real excess = state_.x(leaving.variable) - leaving.bound;
    const Real length = excess / column[to_size(leaving.position)];
    state_.lower(header, column, length);
    state_.place(entering, state_.x(entering) + length);
    run_.basis.exchange(
        {.position = leaving.position, .entering = entering, .leaving = leaving.side});
    rest(bounds, leaving.variable, leaving.side);
}

const State &Values::state() const noexcept
{
    return state_;
}

Limits Values::limits() const noexcept
{
    return sides_.limits();
}

Infeasibility Values::dual() const noexcept
{
    return dual_;
}

std::span<const Real> Values::shifts() const noexcept
{
    return costs_.shifts();
}

void Values::seat(const Bounds &bounds, Seating seating)
{
    dual_ = {};
    const std::size_t variables = run_.basis.statuses().size();
    for (std::size_t j = 0; j < variables; ++j)
    {
        if (run_.basis.statuses()[j] != Status::Basic)
        {
            seat(bounds, to_index(j), seating);
        }
    }
}

void Values::seat(const Bounds &bounds, Index variable, Seating seating)
{
    const std::size_t j = to_size(variable);
    const Kind kind = kind_of(bounds.lower[j], bounds.upper[j]);
    const Real sign = seating == Seating::Keep ? 0.0 : state_.d(variable);
    const Status side = seated(kind, run_.basis.statuses()[j], sign);
    const Kind half = held(kind, side);
    if (seating == Seating::Shift && violation(half, state_.d(variable)) > 0.0)
    {
        correct(variable);
    }
    judge(variable, violation(half, state_.d(variable)));
    run_.basis.move(variable, side);
    rest(bounds, variable, side);
}

void Values::rest(const Bounds &bounds, Index variable, Status side) noexcept
{
    state_.place(variable, value_at(bounds, variable, side));
    sides_.seat(bounds, variable, side, costs_.room(variable, side));
}

void Values::correct(Index variable) noexcept
{
    const Real d = state_.d(variable);
    if (!is_zero(d))
    {
        state_.charge(variable, costs_.shift(variable, -d));
        ++run_.record.shifts;
    }
}

void Values::judge(Index variable, Real wrong) noexcept
{
    dual_.count += wrong > costs_.allowance(variable) ? 1 : 0;
    dual_.sum += wrong;
}

void Values::flip(const Bounds &bounds, std::span<const Index> flipped, const Solves &solves)
{
    if (flipped.empty())
    {
        return;
    }
    for (const Index j : flipped)
    {
        const bool lower = run_.basis.statuses()[to_size(j)] == Status::Lower;
        const Status side = lower ? Status::Upper : Status::Lower;
        run_.basis.move(j, side);
        rest(bounds, j, side);
    }
    state_.lower(run_.basis.header(), solves.flips(), 1.0);
    run_.record.flips += to_offset(flipped.size());
}

}
