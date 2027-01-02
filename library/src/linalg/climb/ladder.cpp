#include "linalg/climb/ladder.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <utility>

namespace biyos::linalg
{

using symbolic::saturated_difference;
using symbolic::saturated_product;
using symbolic::saturated_sum;

void Ladder::Recent::add(Offset cost) noexcept
{
    before = last.value_or(cost);
    last = cost;
}

Offset Ladder::Recent::mean(Offset unseen) const noexcept
{
    return last ? std::midpoint(*last, *before) : unseen;
}

void Ladder::prepare(const symbolic::Load &planned) noexcept
{
    *this = Ladder{};
    planned_ = planned;
}

void Ladder::serve(Index sides, Offset solves) noexcept
{
    count(sides);
    if (weak_ && sides > 0)
    {
        side_.add(solves / sides);
    }
    const Offset cost = weak_ ? saturated_sum(work_, solves) : strict_.total(sides);
    waste_ = saturated_sum(waste_, saturated_difference(cost, planned_.total(sides)));
}

void Ladder::count(Index sides) noexcept
{
    if (sides > 0)
    {
        asked_ = sides;
        gap_ = std::exchange(idle_, 0);
    }
    else
    {
        ++idle_;
    }
    const Offset idle = (std::max)(gap_, idle_);
    sides_ = (asked_ + idle) / (1 + idle);
}

void Ladder::weigh(const symbolic::Load &strict) noexcept
{
    overruns_ = strict.total(sides_) > price() ? overruns_ + 1 : 0;
    strict_ = strict;
    waste_ = weak_ ? 0 : waste_;
    weak_ = false;
}

void Ladder::climbed(Offset work, bool trusted) noexcept
{
    if (trusted && losses_ > 0)
    {
        good_ = {};
    }
    Recent &costs = trusted ? good_ : bad_;
    costs.add(work);
    streak_ = trusted == trusted_ ? streak_ + 1 : 1;
    losses_ = trusted && climb() <= strict_.total(sides_) ? 0 : losses_ + 1;
    waste_ = trusted && weak_ ? waste_ : 0;
    trusted_ = trusted;
    weak_ = trusted;
    work_ = work;
    if (trusted)
    {
        fall_.reset();
    }
}

Offset Ladder::price() const noexcept
{
    return saturated_sum(climb(), stake());
}

numeric::Quota Ladder::quota() const noexcept
{
    return {.growth = saturated_difference(price(), planned_.total(sides_)), .sides = sides_};
}

bool Ladder::dear() const noexcept
{
    const bool gains = gain() > stake();
    const bool spared = waste_ <= patience();
    return weak_ ? gains && spared : gains || !spared;
}

Offset Ladder::climb() const noexcept
{
    const symbolic::Load recent{.factor = good_.mean(planned_.factor),
                                .side = side_.mean(planned_.side)};
    return recent.total(sides_);
}

Offset Ladder::stake() const noexcept
{
    const Real runs = static_cast<Real>(streak_ + 1);
    return symbolic::share_of(bad_.mean(planned_.factor), trusted_ ? 1.0 / runs : runs);
}

Offset Ladder::gain() const noexcept
{
    return saturated_difference(strict_.total(sides_), climb());
}

Offset Ladder::patience() const noexcept
{
    const Index tries = weak_ ? overruns_ : losses_;
    return saturated_product(price(), (std::max)(tries, Index{1}));
}

std::optional<Real> Ladder::first(Real u) noexcept
{
    const Real weak = Tolerances::half_digits(1.0);
    return weak < u ? std::optional(weak) : std::nullopt;
}

std::optional<Real> Ladder::next(Real weak, std::optional<Real> drift, Real u) noexcept
{
    const Real second = std::sqrt(Tolerances::half_digits(1.0) * u);
    if (weak < second)
    {
        before_ = drift;
        const Real fall = fall_.value_or(weak / second);
        const bool reached = !drift || *drift * fall <= kLimit;
        return reached ? std::optional(second) : std::nullopt;
    }
    if (drift && before_)
    {
        fall_ = *drift / *before_;
    }
    return std::nullopt;
}

Index Ladder::corrections(Real drift) noexcept
{
    const Real target = Tolerances::half_digits(1.0);
    Index passes = 0;
    for (Real left = drift; left > target; left *= drift)
    {
        ++passes;
    }
    return passes;
}

}
