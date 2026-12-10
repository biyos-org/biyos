#include "ipm/newton/scaling.hpp"

#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

namespace
{

Real weight_of(const Selection &selection, Index a, Index b) noexcept
{
    const std::size_t i = to_size(a);
    const std::size_t j = to_size(b);
    const bool folded = a != b && selection.columns[i] == selection.columns[j];
    return selection.signs[i] * selection.signs[j] * (folded ? 2.0 : 1.0);
}

void add_block(const Block &block, Entries &entries, std::vector<Real> &weights)
{
    const Selection &selection = block.selection();
    const linalg::Pattern &pattern = block.pattern();
    for (Index b = 0; b < pattern.size(); ++b)
    {
        for (const Index a : pattern.column(b))
        {
            entries.push_back(lower(selection.columns[to_size(a)], selection.columns[to_size(b)]));
            weights.push_back(weight_of(selection, a, b));
        }
    }
}

}

Entries Scaling::prepare(const Blocks &blocks)
{
    blocks_ = &blocks;
    Entries entries;
    weights_.clear();
    starts_.assign(1, 0);
    for (Index k = 0; k < blocks.count(); ++k)
    {
        add_block(blocks.block(k), entries, weights_);
        starts_.push_back(to_index(entries.size()));
    }
    sigma_.assign(entries.size(), 0.0);
    u_.assign(to_size(blocks.size()), 0.0);
    w_.assign(u_.size(), 0.0);
    right_.assign(u_.size(), 0.0);
    du_.assign(u_.size(), 0.0);
    return entries;
}

std::span<Real> Scaling::sigma(Index block) noexcept
{
    return slice_of(std::span<Real>(sigma_), starts_, block);
}

std::span<Real> Scaling::part(std::vector<Real> &all, Index block) const noexcept
{
    return blocks_->slice(std::span<Real>(all), block);
}

void Scaling::scale(const Iterate &iterate)
{
    blocks_->select(iterate.x, iterate.s, u_);
    std::ranges::copy(iterate.w, w_.begin());
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).scale(part(u_, k), part(w_, k), sigma(k));
    }
}

void Scaling::add(std::span<const Offset> slots, std::span<Real> values) const noexcept
{
    for (std::size_t k = 0; k < sigma_.size(); ++k)
    {
        values[to_size(slots[k])] += weights_[k] * sigma_[k];
    }
}

void Scaling::subtract(Real mu, std::span<Real> bx, std::span<Real> bs)
{
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).right_side(part(u_, k), part(w_, k), mu, part(right_, k));
    }
    blocks_->subtract_transposed(right_, bx, bs);
}

void Scaling::recover(Iterate &direction)
{
    blocks_->apply(direction.x, direction.s, du_);
    for (Index k = 0; k < blocks_->count(); ++k)
    {
        blocks_->block(k).recover(sigma(k), part(right_, k), part(du_, k), part(direction.w, k));
    }
}

}
