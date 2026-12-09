#include "ipm/barrier/probing.hpp"

#include "core/numbers.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/step/step.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::ipm
{

Probing::Probing(const Settings &settings, Real power, bool safeguard)
    : Adaptive(settings), power_(power), safeguard_(safeguard)
{
}

void Probing::do_prepare(const Blocks &blocks)
{
    const std::size_t size = to_size(blocks.size());
    du_.assign(size, 0.0);
    u_.assign(size, 0.0);
    w_.assign(size, 0.0);
}

Real Probing::centering(Real average, const Subproblem &subproblem, Probe &probe)
{
    const Iterate &direction = probe.direction(0.0);
    const Lengths lengths = probe.lengths(direction, 1.0);
    blocks().apply(direction.x, direction.s, du_);
    for (std::size_t i = 0; i < u_.size(); ++i)
    {
        u_[i] = subproblem.u[i] + lengths.primal * du_[i];
        w_[i] = subproblem.w[i] + lengths.dual * direction.w[i];
    }
    const Real sigma = std::pow((std::max)(0.0, blocks().average(u_, w_) / average), power_);
    if (safeguard_ && efficiency(average, direction.w) > kEfficiency)
    {
        return sigma / (std::min)(lengths.primal, lengths.dual);
    }
    return sigma;
}

Real Probing::efficiency(Real average, std::span<const Real> dw) const noexcept
{
    const Real total = average * static_cast<Real>(blocks().degree());
    return 1.0 - 2.0 * blocks().complementarity(du_, dw) / total;
}

}
