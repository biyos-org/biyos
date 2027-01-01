#include "linalg/climb/ladder.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos::linalg
{

using symbolic::saturated_product;
using symbolic::saturated_sum;

namespace
{

Offset over(Offset work, Offset least) noexcept
{
    return work - (std::min)(work, least);
}

}

void Ladder::Mean::add(Offset work, Index times) noexcept
{
    sum = saturated_sum(sum, work);
    count += times;
}

Offset Ladder::Mean::of(Offset unseen) const noexcept
{
    return count == 0 ? unseen : sum / count + (sum % count == 0 ? 0 : 1);
}

void Ladder::prepare(const symbolic::Load &planned) noexcept
{
    *this = Ladder{};
    planned_ = planned;
}

void Ladder::serve(Index sides, Offset solves) noexcept
{
    asked_.add(sides);
    if (weak_)
    {
        side_.add(solves, sides);
        waste_ = saturated_sum(waste_, over(solves, saturated_product(planned_.side, sides)));
        return;
    }
    excess_ = saturated_sum(excess_, gain(sides));
}

void Ladder::weigh(const symbolic::Load &strict) noexcept
{
    overruns_ = strict.total(sides()) > price() ? overruns_ + 1 : 0;
    strict_ = strict;
    waste_ = 0;
    weak_ = false;
}

void Ladder::climbed(Offset work, bool trusted) noexcept
{
    Mean &mean = trusted ? good_ : bad_;
    mean.add(work);
    streak_ = trusted == trusted_ ? streak_ + 1 : 1;
    trusted_ = trusted;
    weak_ = trusted;
    excess_ = 0;
    if (trusted)
    {
        waste_ = saturated_sum(waste_, over(work, planned_.factor));
        fall_.reset();
    }
}

Offset Ladder::price() const noexcept
{
    return saturated_sum(climb(sides()), stake());
}

numeric::Quota Ladder::quota() const noexcept
{
    return {.growth = over(price(), planned_.total(sides())), .sides = sides()};
}

bool Ladder::dear() const noexcept
{
    return (std::max)(gain(sides()), excess_) > stake() && waste_ <= patience();
}

Offset Ladder::sides() const noexcept
{
    return asked_.of(0);
}

Offset Ladder::climb(Offset sides) const noexcept
{
    const symbolic::Load mean{.factor = good_.of(planned_.factor), .side = side_.of(planned_.side)};
    return mean.total(sides);
}

Offset Ladder::stake() const noexcept
{
    const Real runs = static_cast<Real>(streak_ + 1);
    return symbolic::share_of(bad_.of(planned_.factor), trusted_ ? 1.0 / runs : runs);
}

Offset Ladder::gain(Offset sides) const noexcept
{
    return over(strict_.total(sides), climb(sides));
}

Offset Ladder::patience() const noexcept
{
    return saturated_product(price(), (std::max)(overruns_, Index{1}));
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
