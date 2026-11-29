#include "linalg/scale/ruiz.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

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

Ruiz::Ruiz(int sweeps, Real tolerance) noexcept : sweeps_(sweeps), tolerance_(tolerance) {}

Scaling::Capabilities Ruiz::capabilities() const noexcept
{
    return {.matching = false, .rank = false};
}

void Ruiz::prepare(Index size, Offset)
{
    norms_.assign(to_size(size), 0.0);
    zero_rows_.assign(to_size(size), true);
}

void Ruiz::fill(const Pattern &pattern, std::span<const Real> values, Scale &scale)
{
    if (norms_.size() != to_size(pattern.size()))
    {
        throw Error(ErrorKind::Internal, "ruiz scaling", "was not prepared for the matrix");
    }
    mark(pattern, values);
    for (int sweep = 0; sweep < sweeps_; ++sweep)
    {
        measure(pattern, values, scale.d);
        if (balanced())
        {
            return;
        }
        rescale(scale.d);
    }
}

void Ruiz::mark(const Pattern &pattern, std::span<const Real> values)
{
    std::fill(zero_rows_.begin(), zero_rows_.end(), true);
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    for (std::size_t j = 0; j < zero_rows_.size(); ++j)
    {
        for (auto k = to_size(starts[j]); k < to_size(starts[j + 1]); ++k)
        {
            if (!is_zero(values[k]))
            {
                zero_rows_[to_size(rows[k])] = false;
                zero_rows_[j] = false;
            }
        }
    }
}

void Ruiz::measure(const Pattern &pattern, std::span<const Real> values, std::span<const Real> d)
{
    std::ranges::fill(norms_, 0.0);
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    for (std::size_t j = 0; j < norms_.size(); ++j)
    {
        for (auto k = to_size(starts[j]); k < to_size(starts[j + 1]); ++k)
        {
            const std::size_t i = to_size(rows[k]);
            const Real scaled = d[i] * std::abs(values[k]) * d[j];
            norms_[i] = (std::max)(norms_[i], scaled);
            norms_[j] = (std::max)(norms_[j], scaled);
        }
    }
}

bool Ruiz::balanced() const noexcept
{
    for (std::size_t i = 0; i < norms_.size(); ++i)
    {
        if (!zero_rows_[i] && std::abs(norms_[i] - 1.0) > tolerance_)
        {
            return false;
        }
    }
    return true;
}

void Ruiz::rescale(std::span<Real> d) const noexcept
{
    for (std::size_t i = 0; i < norms_.size(); ++i)
    {
        d[i] = rescaled(d[i], norms_[i]);
    }
}

}
