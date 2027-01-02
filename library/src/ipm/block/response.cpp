#include "ipm/block/response.hpp"

#include "core/numbers.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/blocks.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::ipm
{

Response::Response(const Blocks &blocks)
    : blocks_(blocks), starts_{0}, right_(to_size(blocks.size())), force_(right_.size())
{
    for (Index k = 0; k < blocks.count(); ++k)
    {
        const std::size_t entries = to_size(blocks.block(k).pattern().entries());
        starts_.push_back(starts_.back() + to_index(entries));
    }
    sigma_.assign(to_size(starts_.back()), 0.0);
}

void Response::dual(std::span<const Real> u,
                    std::span<const Real> w,
                    std::span<const Real> du,
                    Real mu,
                    std::span<Real> dw)
{
    for (Index k = 0; k < blocks_.count(); ++k)
    {
        const Block &block = blocks_.block(k);
        const std::span<const Real> uk = blocks_.slice(u, k);
        const std::span<const Real> wk = blocks_.slice(w, k);
        const std::span<Real> sigma = slice_of(std::span<Real>(sigma_), starts_, k);
        const std::span<Real> right = blocks_.slice(std::span<Real>(right_), k);
        block.scale(uk, wk, sigma);
        block.right_side(uk, wk, mu, right);
        block.recover(sigma, right, blocks_.slice(du, k), blocks_.slice(dw, k));
    }
}

Real Response::bend(std::span<const Real> u, std::span<const Real> w, std::span<const Real> du)
{
    std::ranges::fill(right_, 0.0);
    for (Index k = 0; k < blocks_.count(); ++k)
    {
        const Block &block = blocks_.block(k);
        const std::span<Real> sigma = slice_of(std::span<Real>(sigma_), starts_, k);
        const std::span<const Real> right = blocks_.slice(std::span<const Real>(right_), k);
        const std::span<Real> force = blocks_.slice(std::span<Real>(force_), k);
        block.scale(blocks_.slice(u, k), blocks_.slice(w, k), sigma);
        block.recover(sigma, right, blocks_.slice(du, k), force);
    }
    return -std::inner_product(du.begin(), du.end(), force_.begin(), 0.0);
}

}
