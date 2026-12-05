#include "ipm/step/step.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/utils/prepared.hpp"

namespace biyos::ipm
{

void Step::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    u_.assign(to_size(blocks.size()), 0.0);
    du_.assign(u_.size(), 0.0);
}

Lengths Step::lengths(const Iterate &iterate, const Iterate &direction, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "step");
    check_prepared(blocks_ != nullptr, "step", "lengths");
    blocks_->select(iterate.x, iterate.s, u_);
    blocks_->apply(direction.x, direction.s, du_);
    return do_lengths(*blocks_, u_, du_, iterate.w, direction.w, mu);
}

void Step::reset(Iterate &iterate, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "reset");
    check_prepared(blocks_ != nullptr, "step", "reset");
    blocks_->select(iterate.x, iterate.s, u_);
    do_reset(*blocks_, u_, mu, iterate.w);
}

}
