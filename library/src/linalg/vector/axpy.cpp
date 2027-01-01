#include "linalg/vector/axpy.hpp"

#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

void axpy(Real length, std::span<const Real> x, std::span<Real> y) noexcept
{
    for (std::size_t i = 0; i < y.size(); ++i)
    {
        y[i] += length * x[i];
    }
}

}
