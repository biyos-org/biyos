#include "ipm/fallback.hpp"

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/outcome.hpp"

#include <algorithm>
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

Index Fallback::last() const noexcept
{
    return limit_;
}

bool Fallback::excused() const noexcept
{
    return held() && outcome_->misses == stopping::Misses::Excused;
}

bool Fallback::yields(const Outcome &later, Claim claim) const noexcept
{
    const bool counted = excused() && later.misses == stopping::Misses::Counted;
    return claim >= claim_ || (counted && claim != Claim::None);
}

Claim Fallback::claim() const noexcept
{
    return claim_;
}

bool Fallback::saddle() const noexcept
{
    return held() && left_;
}

bool Fallback::refuted() const noexcept
{
    return held() && outcome_->report.saddle;
}

bool Fallback::doubtful() const noexcept
{
    return claim_ == Claim::Local && !left_ && !definite();
}

bool Fallback::definite() const noexcept
{
    return !held() || outcome_->definite;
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
    left_ = false;
    outcome_ = std::move(outcome);
}

void Fallback::leave(Outcome saddle, Index limit) noexcept
{
    hold(std::move(saddle), Claim::Local, limit);
    left_ = true;
}

void Fallback::refute(Index limit) noexcept
{
    claim_ = Claim::None;
    outcome_->report.saddle = true;
    allow(limit);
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

void Fallback::prolong(Index limit) noexcept
{
    limit_ = (std::max)(limit_, limit);
}

void Fallback::reopen(Index limit) noexcept
{
    allow(limit);
    left_ = false;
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
