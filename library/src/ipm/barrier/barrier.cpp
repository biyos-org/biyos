#include "ipm/barrier/barrier.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/utils/prepared.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace biyos::ipm
{

void Barrier::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    scratch_.assign(to_size(blocks.size()), 0.0);
}

namespace
{

Shift shift_of(Real mu, Real next) noexcept
{
    return {.mu = next, .changed = !identical(mu, next)};
}

Real decreased(Real mu, Real lowest) noexcept
{
    return (std::max)(lowest, (std::min)(Barrier::kLinear * mu, std::pow(mu, Barrier::kPower)));
}

}

Shift Barrier::update(Real mu, const Subproblem &subproblem, Probe &probe, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "barrier");
    check_prepared(blocks_ != nullptr, "barrier", "update");
    return shift_of(mu, do_update(mu, subproblem, probe));
}

Shift Barrier::accepted(Real mu)
{
    check_prepared(blocks_ != nullptr, "barrier", "accepted");
    return shift_of(mu, do_accepted(mu));
}

Shift Barrier::restored(Real mu)
{
    check_prepared(blocks_ != nullptr, "barrier", "restored");
    return shift_of(mu, do_restored(mu));
}

Real Barrier::do_accepted(Real mu) noexcept
{
    return mu;
}

Real Barrier::do_restored(Real mu) noexcept
{
    return mu;
}

Real Barrier::error_of(const Subproblem &subproblem, Real mu) noexcept
{
    blocks_->gaps(subproblem.u, subproblem.w, mu, scratch_);
    const Real complementarity = linalg::infinity_norm(scratch_) / subproblem.scale;
    return linalg::infinity_norm(std::array{subproblem.infeasibility, complementarity});
}

Real Barrier::decrease(Real mu, const Subproblem &subproblem) noexcept
{
    const Real lowest = Tolerances::barrier_floor(subproblem.threshold);
    Real next = decreased(mu, lowest);
    while (next < mu && error_of(subproblem, mu) <= kAccuracy * mu)
    {
        mu = next;
        next = decreased(mu, lowest);
    }
    return mu;
}

}
