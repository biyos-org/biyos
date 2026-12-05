#include "ipm/barrier/barrier.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/utils/prepared.hpp"
#include "linalg/vector/norm.hpp"

#include <array>

namespace biyos::ipm
{

void Barrier::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    scratch_.assign(to_size(blocks.size()), 0.0);
}

Real Barrier::update(Real mu, const Subproblem &subproblem, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "barrier");
    check_prepared(blocks_ != nullptr, "barrier", "update");
    return do_update(mu, subproblem);
}

Real Barrier::error_of(const Subproblem &subproblem, Real mu) noexcept
{
    blocks_->gaps(subproblem.u, subproblem.w, mu, scratch_);
    const Real complementarity = linalg::infinity_norm(scratch_) / subproblem.scale;
    return linalg::infinity_norm(std::array{subproblem.infeasibility, complementarity});
}

}
