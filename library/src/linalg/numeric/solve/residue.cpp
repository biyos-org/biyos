#include "linalg/numeric/solve/residue.hpp"

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

namespace biyos::linalg::numeric
{

void Residue::prepare(Index size, Offset entries)
{
    values_.assign(to_size(entries), 0.0);
    side_ = Block(size, 1);
    rest_ = Block(size, 1);
}

void Residue::widen(Index width)
{
    if (width > side_.columns())
    {
        Block side(side_.rows(), width);
        Block rest(rest_.rows(), width);
        side_ = std::move(side);
        rest_ = std::move(rest);
    }
}

void Residue::hold(std::span<const Real> values)
{
    std::ranges::copy(values, values_.begin());
}

void Residue::keep(Tile<const Real> side)
{
    for (Index j = 0; j < side.columns(); ++j)
    {
        std::ranges::copy(side.column(j), side_.column(j).begin());
    }
}

Tile<Real> Residue::of(const Pattern &pattern, Tile<const Real> solution)
{
    const Symmetric a(pattern, values_);
    for (Index j = 0; j < solution.columns(); ++j)
    {
        const std::span<const Real> side = side_.column(j);
        const std::span<Real> rest = rest_.column(j);
        a.apply(solution.column(j), rest);
        for (std::size_t i = 0; i < rest.size(); ++i)
        {
            rest[i] = side[i] - rest[i];
        }
    }
    return tile_of(rest_).part(0, 0, {solution.rows(), solution.columns()});
}

}
