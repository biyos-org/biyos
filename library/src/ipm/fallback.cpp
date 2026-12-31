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
    return held() && (claim_ == Claim::Global || iteration >= limit_);
}

Claim Fallback::claim() const noexcept
{
    return claim_;
}

void Fallback::hold(Outcome outcome, Claim claim) noexcept
{
    limit_ = 2 * outcome.iterations;
    claim_ = claim;
    outcome_ = std::move(outcome);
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
