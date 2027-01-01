#include "linalg/sparse/norms.hpp"

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

template <Pairing Order> Real size_of(Real left, Real value, Real right) noexcept
{
    if constexpr (Order == Pairing::Paired)
    {
        return std::abs(left * right * value);
    }
    else
    {
        return left * std::abs(value) * right;
    }
}

template <Pairing Order>
void gather(const Pattern &pattern,
            std::span<const Real> values,
            std::span<const Real> scale,
            std::span<Real> largest) noexcept
{
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    std::size_t k = to_size(starts[0]);
    for (std::size_t j = 0; j < largest.size(); ++j)
    {
        const std::size_t end = to_size(starts[j + 1]);
        Real most = largest[j];
        for (; k < end; ++k)
        {
            const std::size_t i = to_size(rows[k]);
            const Real size = size_of<Order>(scale[i], values[k], scale[j]);
            largest[i] = (std::max)(largest[i], size);
            most = (std::max)(most, size);
        }
        largest[j] = most;
    }
}

}

void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    Pairing pairing,
                    std::span<Real> largest) noexcept
{
    std::ranges::fill(largest, 0.0);
    switch (pairing)
    {
    case Pairing::Chained:
        gather<Pairing::Chained>(pattern, values, scale, largest);
        return;
    case Pairing::Paired:
        gather<Pairing::Paired>(pattern, values, scale, largest);
        return;
    }
}

}
