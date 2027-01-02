#include "linalg/scale/ruiz.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>

namespace biyos::linalg
{

namespace
{

Real rescaled(Real factor, Real norm) noexcept
{
    if (is_zero(norm))
    {
        return factor;
    }
    const Real next = factor / std::sqrt(norm);
    return std::isnormal(next) ? next : factor;
}

}

Ruiz::Ruiz(int sweeps, Real tolerance, Norms norms) noexcept
    : sweeps_(sweeps), tolerance_(tolerance), norms_(std::move(norms))
{
}

Scaling::Capabilities Ruiz::capabilities() const noexcept
{
    return {.matching = false, .rank = false};
}

void Ruiz::prepare(Index size, Offset entries)
{
    norms_.prepare(size, entries);
    largest_.assign(to_size(size), 0.0);
    zero_rows_.assign(to_size(size), true);
}

void Ruiz::fill(const Pattern &pattern, std::span<const Real> values, Scale &scale)
{
    if (largest_.size() != to_size(pattern.size()))
    {
        throw Error(ErrorKind::Internal, "ruiz scaling", "was not prepared for the matrix");
    }
    for (int sweep = 0; sweep < sweeps_; ++sweep)
    {
        norms_.measure(pattern, values, scale.d, Pairing::Chained, largest_);
        if (sweep == 0)
        {
            mark();
        }
        if (balanced())
        {
            return;
        }
        rescale(scale.d);
    }
}

void Ruiz::mark()
{
    for (std::size_t i = 0; i < largest_.size(); ++i)
    {
        zero_rows_[i] = is_zero(largest_[i]);
    }
}

bool Ruiz::balanced() const noexcept
{
    for (std::size_t i = 0; i < largest_.size(); ++i)
    {
        if (!zero_rows_[i] && std::abs(largest_[i] - 1.0) > tolerance_)
        {
            return false;
        }
    }
    return true;
}

void Ruiz::rescale(std::span<Real> d) const noexcept
{
    for (std::size_t i = 0; i < largest_.size(); ++i)
    {
        d[i] = rescaled(d[i], largest_[i]);
    }
}

}
