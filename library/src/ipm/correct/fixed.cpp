#include "ipm/correct/fixed.hpp"

#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>

namespace biyos::ipm
{

Delta Fixed::first(Real) const noexcept
{
    return {.w = kDelta, .c = kDelta};
}

std::optional<Delta> Fixed::retry(const linalg::Report &, const linalg::Inertia &, Real) noexcept
{
    return std::nullopt;
}

}
