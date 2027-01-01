#include "linalg/climb/ladder.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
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

void Ladder::Mean::add(Offset work) noexcept
{
    sum = saturated_sum(sum, work);
    ++count;
}

Offset Ladder::Mean::of(Offset unseen) const noexcept
{
    return count == 0 ? unseen : sum / count;
}

void Ladder::prepare(Offset planned) noexcept
{
    *this = Ladder{};
    planned_ = planned;
}

void Ladder::serve(Offset solves, Offset least) noexcept
{
    if (weak_)
    {
        good_.sum = saturated_sum(good_.sum, solves);
        waste_ = saturated_sum(waste_, over(solves, least));
        return;
    }
    solves_ = solves;
    excess_ = saturated_sum(excess_, gain());
}

void Ladder::weigh(Offset strict) noexcept
{
    overruns_ = strict > price() ? overruns_ + 1 : 0;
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
        waste_ = saturated_sum(waste_, over(work, planned_));
        fall_.reset();
    }
}

Offset Ladder::price() const noexcept
{
    return over(saturated_sum(climb(), stake()), solves_);
}

bool Ladder::dear() const noexcept
{
    return (std::max)(gain(), excess_) > stake() && waste_ <= patience();
}

Offset Ladder::climb() const noexcept
{
    return good_.of(saturated_sum(planned_, solves_));
}

Offset Ladder::stake() const noexcept
{
    const Real runs = static_cast<Real>(streak_ + 1);
    return symbolic::share_of(bad_.of(planned_), trusted_ ? 1.0 / runs : runs);
}

Offset Ladder::gain() const noexcept
{
    return over(saturated_sum(strict_, solves_), climb());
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
