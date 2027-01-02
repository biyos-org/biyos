#pragma once

#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

void axpy(Real length, std::span<const Real> x, std::span<Real> y) noexcept;

inline void axpy(Real length,
                 std::span<const Real> x,
                 std::span<Real> y,
                 std::span<const Index> rows) noexcept
{
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        y[to_size(rows[i])] += length * x[i];
    }
}

}
