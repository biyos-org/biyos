#include "ipm/step/step.hpp"

#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/utils/prepared.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace biyos::ipm
{

Length row_length(bool linear) noexcept
{
    return linear ? &Lengths::dual : &Lengths::primal;
}

Stride stride_of(Lengths lengths, Length rows) noexcept
{
    return {.primal = lengths.primal, .rows = lengths.*rows, .bounds = lengths.dual};
}

Lengths longest(const Blocks &blocks,
                std::span<const Real> u,
                std::span<const Real> du,
                std::span<const Real> w,
                std::span<const Real> dw,
                Real fraction) noexcept
{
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

void advance(std::span<const Real> from,
             std::span<const Real> direction,
             Real length,
             std::span<Real> to) noexcept
{
    for (std::size_t i = 0; i < to.size(); ++i)
    {
        to[i] = from[i] + length * direction[i];
    }
}

void Step::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    u_.assign(to_size(blocks.size()), 0.0);
    du_.assign(u_.size(), 0.0);
    w_.assign(u_.size(), 0.0);
}

Lengths Step::lengths(const Iterate &iterate, const Iterate &direction, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "step");
    check_prepared(blocks_ != nullptr, "step", "lengths");
    blocks_->select(iterate.x, iterate.s, u_);
    blocks_->apply(direction.x, direction.s, du_);
    return do_lengths(*blocks_, u_, du_, iterate.w, direction.w, mu);
}

Lengths Step::reach(const Iterate &iterate, const Iterate &direction, Real fraction, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "step");
    check_prepared(blocks_ != nullptr, "step", "reach");
    blocks_->select(iterate.x, iterate.s, u_);
    blocks_->apply(direction.x, direction.s, du_);
    return longest(*blocks_, u_, du_, iterate.w, direction.w, fraction);
}

void Step::reset(Iterate &iterate, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "reset");
    check_prepared(blocks_ != nullptr, "step", "reset");
    blocks_->select(iterate.x, iterate.s, u_);
    do_reset(*blocks_, u_, mu, iterate.w);
}

void Step::reset(Iterate &iterate, std::span<const Index> entries, Real mu, Timing timing)
{
    if (entries.empty())
    {
        return;
    }
    const Timer timer(timing.stream, timing.tree, "ipm", "reset");
    check_prepared(blocks_ != nullptr, "step", "reset");
    blocks_->select(iterate.x, iterate.s, u_);
    std::ranges::copy(iterate.w, w_.begin());
    do_reset(*blocks_, u_, mu, w_);
    for (const Index k : entries)
    {
        iterate.w[to_size(k)] = w_[to_size(k)];
    }
}

}
