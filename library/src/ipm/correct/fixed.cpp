#include "ipm/correct/fixed.hpp"

#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <optional>

namespace biyos::ipm
{

Delta Fixed::first(Real) noexcept
{
    trial_ = {.w = (std::max)(kDelta, kShrink * trial_.w), .c = kDelta};
    return trial_;
}

std::optional<Delta> Fixed::retry(const linalg::Report &, const linalg::Inertia &, Real mu) noexcept
{
    return stronger(mu);
}

std::optional<Delta> Fixed::stronger(Real) noexcept
{
    const Real grown = kGrowth * trial_.w;
    if (!definite_ || grown > kCeiling)
    {
        trial_.w = kDelta;
        return std::nullopt;
    }
    trial_.w = grown;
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
