#include "ipm/block/blocks.hpp"

#include "core/numbers.hpp"
#include "core/numeric/lesser.hpp"
#include "core/numeric/limits.hpp"
#include "ipm/block/block.hpp"
#include "ipm/block/orthant.hpp"
#include "ipm/form/form.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

Blocks::Blocks(const Form &form) : starts_{0}
{
    auto orthant = std::make_unique<Orthant>(form);
    orthant_ = orthant.get();
    add(std::move(orthant));
}

void Blocks::add(std::unique_ptr<Block> block)
{
    starts_.push_back(starts_.back() + block->size());
    blocks_.push_back(std::move(block));
}

Index Blocks::count() const noexcept
{
    return to_index(blocks_.size());
}

Index Blocks::size() const noexcept
{
    return starts_.back();
}

const Block &Blocks::block(Index k) const noexcept
{
    return *blocks_[to_size(k)];
}

std::span<Real> Blocks::slice(std::span<Real> all, Index k) const noexcept
{
    return slice_of(all, starts_, k);
}

std::span<const Real> Blocks::slice(std::span<const Real> all, Index k) const noexcept
{
    return slice_of(all, starts_, k);
}

Duals Blocks::duals(std::span<const Real> w) const noexcept
{
    return orthant_->duals(slice(w, 0));
}

Index Blocks::degree() const noexcept
{
    Index sum = 0;
    for (Index k = 0; k < count(); ++k)
    {
        sum += block(k).degree();
    }
    return sum;
}

void Blocks::select(std::span<const Real> x,
                    std::span<const Real> s,
                    std::span<Real> u) const noexcept
{
    for (Index k = 0; k < count(); ++k)
    {
        ipm::select(block(k).selection(), x, s, slice(u, k));
    }
}

void Blocks::apply(std::span<const Real> dx,
                   std::span<const Real> ds,
                   std::span<Real> du) const noexcept
{
    for (Index k = 0; k < count(); ++k)
    {
        ipm::apply(block(k).selection(), dx, ds, slice(du, k));
    }
}

void Blocks::subtract_transposed(std::span<const Real> w,
                                 std::span<Real> x,
                                 std::span<Real> s) const noexcept
{
    for (Index k = 0; k < count(); ++k)
    {
        ipm::subtract_transposed(block(k).selection(), slice(w, k), x, s);
    }
}

void Blocks::multiply_transposed(std::span<const Real> w,
                                 std::span<Real> x,
                                 std::span<Real> s) const noexcept
{
    std::ranges::fill(x, 0.0);
    std::ranges::fill(s, 0.0);
    subtract_transposed(w, x, s);
    std::ranges::transform(x, x.begin(), std::negate());
    std::ranges::transform(s, s.begin(), std::negate());
}

Real Blocks::complementarity(std::span<const Real> u, std::span<const Real> w) const noexcept
{
    Real sum = 0.0;
    for (Index k = 0; k < count(); ++k)
    {
        sum += block(k).complementarity(slice(u, k), slice(w, k));
    }
    return sum;
}

Real Blocks::average(std::span<const Real> u, std::span<const Real> w) const noexcept
{
    const Index total = degree();
    return total == 0 ? 0.0 : complementarity(u, w) / static_cast<Real>(total);
}

Real Blocks::centrality(std::span<const Real> u,
                        std::span<const Real> w,
                        Real average) const noexcept
{
    Real least = kInfinity;
    for (Index k = 0; k < count(); ++k)
    {
        least = lesser(least, block(k).centrality(slice(u, k), slice(w, k), average));
    }
    return least;
}

Real Blocks::barrier(std::span<const Real> u) const noexcept
{
    Real sum = 0.0;
    for (Index k = 0; k < count(); ++k)
    {
        sum += block(k).barrier(slice(u, k));
    }
    return sum;
}

Real Blocks::magnitude(std::span<const Real> u) const noexcept
{
    Real sum = 0.0;
    for (Index k = 0; k < count(); ++k)
    {
        sum += block(k).magnitude(slice(u, k));
    }
    return sum;
}

Real Blocks::slope(std::span<const Real> u, std::span<const Real> du) const noexcept
{
    Real sum = 0.0;
    for (Index k = 0; k < count(); ++k)
    {
        sum += block(k).slope(slice(u, k), slice(du, k));
    }
    return sum;
}

void Blocks::gaps(std::span<const Real> u,
                  std::span<const Real> w,
                  Real mu,
                  std::span<Real> out) const noexcept
{
    for (Index k = 0; k < count(); ++k)
    {
        block(k).gaps(slice(u, k), slice(w, k), mu, slice(out, k));
    }
}

void Blocks::rounding(std::span<const Real> u,
                      std::span<const Real> w,
                      std::span<Real> out) const noexcept
{
    for (Index k = 0; k < count(); ++k)
    {
        block(k).rounding(slice(u, k), slice(w, k), slice(out, k));
    }
}

Index Blocks::widen(std::span<Real> x, std::span<const Real> u, Real floor) noexcept
{
    return orthant_->widen(x, slice(u, 0), floor);
}

void Blocks::loosen(const Form &form) noexcept
{
    orthant_->loosen(form);
}

void Blocks::tighten(const Form &form) noexcept
{
    orthant_->tighten(form);
}

std::vector<Real> Blocks::least(const Form &form, Real mu) const
{
    std::vector<Real> least = orthant_->least(form, mu);
    least.resize(to_size(size()), 0.0);
    return least;
}

std::vector<Index> Blocks::take(std::span<const Real> z,
                                std::span<const Real> least,
                                std::span<Real> w) const
{
    return orthant_->take(z, slice(least, 0), slice(w, 0));
}

}
