#include "ipm/form/gaps.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::ipm
{

void gaps(const Side &side, Real mu, std::span<Real> out) noexcept
{
    std::ranges::fill(out, 0.0);
    for (const Index k : side.finite)
    {
        const std::size_t at = to_size(k);
        out[at] = side.sign * (side.point[at] - side.bound[at]) * side.multiplier[at] - mu;
    }
}

}
