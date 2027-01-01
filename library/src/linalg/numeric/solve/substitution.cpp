#include "linalg/numeric/solve/substitution.hpp"

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/notices.hpp"
#include "linalg/numeric/solve/sweep.hpp"
#include "linalg/numeric/solve/work.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg::numeric
{

namespace
{

void multiply(Tile<Real> block, std::span<const Real> scale)
{
    for (Index c = 0; c < block.columns(); ++c)
    {
        const std::span<Real> column = block.column(c);
        for (std::size_t i = 0; i < column.size(); ++i)
        {
            column[i] *= scale[i];
        }
    }
}

}

Substitution::Substitution(const Factors &factors,
                           Kernel &kernel,
                           std::span<const Real> scale,
                           Work &work)
    : factors_(factors), scale_(scale), work_(work), sweep_(factors, kernel, work)
{
}

void Substitution::fit(Index width, Stream stream)
{
    const Extent extent = extent_of(factors_.store, factors_.children);
    if (work_.grow(extent, width))
    {
        announce(stream, Regrowth{.extent = extent, .columns = width});
    }
}

void Substitution::run(Part part, Tile<Real> block, const Timing &timing)
{
    switch (part)
    {
    case Part::All:
        lower(block, timing);
        sweep_.divide(block, timing);
        upper(block, timing);
        return;
    case Part::Lower:
        lower(block, timing);
        return;
    case Part::Diagonal:
        sweep_.divide(block, timing);
        return;
    case Part::Upper:
        upper(block, timing);
        return;
    case Part::DiagonalUpper:
        sweep_.divide(block, timing);
        upper(block, timing);
        return;
    }
}

void Substitution::lower(Tile<Real> block, const Timing &timing)
{
    multiply(block, scale_);
    sweep_.forward(block, timing);
}

void Substitution::upper(Tile<Real> block, const Timing &timing)
{
    sweep_.backward(block, timing);
    multiply(block, scale_);
}

}
