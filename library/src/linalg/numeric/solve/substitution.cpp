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

Passes passes_of(Part part) noexcept
{
    switch (part)
    {
    case Part::All:
        return {.lower = true, .diagonal = true, .upper = true};
    case Part::Lower:
        return {.lower = true};
    case Part::Diagonal:
        return {.diagonal = true};
    case Part::Upper:
        return {.upper = true};
    case Part::DiagonalUpper:
        return {.diagonal = true, .upper = true};
    }
    return {};
}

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
    const Extent extent = work_.place(factors_.store, factors_.cut);
    if (work_.grow(extent, width))
    {
        announce(stream, Regrowth{.extent = extent, .columns = width});
    }
}

void Substitution::run(Part part, Tile<Real> block, const Timing &timing)
{
    const Passes passes = passes_of(part);
    if (passes.lower)
    {
        multiply(block, scale_);
    }
    sweep_.run(block, passes, timing);
    if (passes.upper)
    {
        multiply(block, scale_);
    }
}

}
