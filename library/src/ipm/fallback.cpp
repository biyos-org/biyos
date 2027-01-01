#include "ipm/fallback.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/outcome.hpp"

#include <utility>

namespace biyos::ipm
{

bool Fallback::held() const noexcept
{
    return outcome_.has_value();
}

bool Fallback::spent(Index iteration) const noexcept
{
    return held() && iteration >= limit_;
}

bool Fallback::excused() const noexcept
{
    return held() && outcome_->misses == stopping::Misses::Excused;
}

Claim Fallback::claim() const noexcept
{
    return claim_;
}

const Iterate &Fallback::iterate() const noexcept
{
    return outcome_->iterate;
}

void Fallback::hold(Outcome outcome, Claim claim, Index limit) noexcept
{
    limit_ = limit;
    claim_ = claim;
    extended_ = false;
    outcome_ = std::move(outcome);
}

void Fallback::swap(Outcome &outcome) noexcept
{
    extended_ = false;
    std::swap(*outcome_, outcome);
}

void Fallback::allow(Index limit) noexcept
{
    limit_ = limit;
}

void Fallback::extend(Index limit) noexcept
{
    limit_ = extended_ ? limit_ : limit;
    extended_ = true;
}

Outcome Fallback::take(const stopping::Report &last, Index iterations)
{
    Outcome outcome = *std::move(outcome_);
    outcome_.reset();
    outcome.iterations = iterations;
    stopping::adopt_limits(outcome.report, last);
    return outcome;
}

}
