#include "ipm/correct/fixed.hpp"

#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <optional>

namespace biyos::ipm
{

Delta Fixed::first(Real, Real) noexcept
{
    trial_ = {.w = kDelta, .c = 0.0};
    return trial_;
}

std::optional<Delta> Fixed::retry(const linalg::Report &, const linalg::Inertia &, Real mu) noexcept
{
    if (trial_.c > 0.0)
    {
        return stronger(mu);
    }
    trial_.c = kDelta;
    return trial_;
}

std::optional<Delta> Fixed::stronger(Real) noexcept
{
    trial_.w *= kGrowth;
    if (!definite_ || trial_.w > kCeiling)
    {
        return std::nullopt;
    }
    return trial_;
}

Delta Fixed::retained(Delta delta) const noexcept
{
    return {.w = (std::max)(delta.w - kDelta, 0.0), .c = 0.0};
}

void Fixed::do_prepare(const linalg::LinearSolver::Capabilities &, bool definite)
{
    definite_ = definite;
}

}
