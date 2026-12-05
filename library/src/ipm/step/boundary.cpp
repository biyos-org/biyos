#include "ipm/step/boundary.hpp"

#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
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
    const Real fraction = (std::max)(kFraction, 1.0 - mu);
    Lengths lengths{.primal = 1.0, .dual = 1.0};
    for (Index k = 0; k < blocks.count(); ++k)
    {
        const Block &block = blocks.block(k);
        const Real primal = block.step(blocks.slice(u, k), blocks.slice(du, k), fraction);
        const Real dual = block.dual_step(blocks.slice(w, k), blocks.slice(dw, k), fraction);
        lengths.primal = lesser(lengths.primal, primal);
        lengths.dual = lesser(lengths.dual, dual);
    }
    return lengths;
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
