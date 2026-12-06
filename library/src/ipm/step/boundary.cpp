#include "ipm/step/boundary.hpp"

#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/step/step.hpp"

#include <algorithm>
#include <span>

namespace biyos::ipm
{

Lengths Boundary::do_lengths(const Blocks &blocks,
                             std::span<const Real> u,
                             std::span<const Real> du,
                             std::span<const Real> w,
                             std::span<const Real> dw,
                             Real mu) const noexcept
{
    return longest(blocks, u, du, w, dw, (std::max)(kFraction, 1.0 - mu));
}

void Boundary::do_reset(const Blocks &blocks,
                        std::span<const Real> u,
                        Real mu,
                        std::span<Real> w) const noexcept
{
    for (Index k = 0; k < blocks.count(); ++k)
    {
        blocks.block(k).reset(blocks.slice(u, k), mu, kDeviation, blocks.slice(w, k));
    }
}

}
