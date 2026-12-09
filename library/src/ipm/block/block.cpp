#include "ipm/block/block.hpp"

#include "core/numbers.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <utility>

namespace biyos::ipm
{

namespace
{

template <typename T> T &entry(std::span<T> x, std::span<T> s, Index column) noexcept
{
    const std::size_t at = to_size(column);
    return at < x.size() ? x[at] : s[at - x.size()];
}

}

void select(const Selection &selection,
            std::span<const Real> x,
            std::span<const Real> s,
            std::span<Real> u) noexcept
{
    for (std::size_t k = 0; k < u.size(); ++k)
    {
        u[k] = selection.signs[k] * (entry(x, s, selection.columns[k]) - selection.offsets[k]);
    }
}

void apply(const Selection &selection,
           std::span<const Real> dx,
           std::span<const Real> ds,
           std::span<Real> du) noexcept
{
    for (std::size_t k = 0; k < du.size(); ++k)
    {
        du[k] = selection.signs[k] * entry(dx, ds, selection.columns[k]);
    }
}

void subtract_transposed(const Selection &selection,
                         std::span<const Real> w,
                         std::span<Real> x,
                         std::span<Real> s) noexcept
{
    for (std::size_t k = 0; k < w.size(); ++k)
    {
        entry(x, s, selection.columns[k]) -= selection.signs[k] * w[k];
    }
}

Block::Block(Selection selection, linalg::Pattern pattern)
    : selection_(std::move(selection)), pattern_(std::move(pattern))
{
}

Index Block::size() const noexcept
{
    return to_index(selection_.columns.size());
}

const Selection &Block::selection() const noexcept
{
    return selection_;
}

std::span<Real> Block::offsets() noexcept
{
    return selection_.offsets;
}

const linalg::Pattern &Block::pattern() const noexcept
{
    return pattern_;
}

void Block::recover(std::span<const Real> sigma,
                    std::span<const Real> right,
                    std::span<const Real> du,
                    std::span<Real> dw) const
{
    linalg::Symmetric(pattern_, sigma).apply(du, dw);
    for (std::size_t k = 0; k < dw.size(); ++k)
    {
        dw[k] = -right[k] - dw[k];
    }
}

}
