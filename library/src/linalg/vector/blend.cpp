#include "linalg/vector/blend.hpp"

#include "core/numbers.hpp"

#include <cstddef>
#include <span>

namespace biyos::linalg
{

void blend(std::span<const Real> from,
           std::span<const Real> to,
           Real t,
           std::span<Real> out) noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = from[i] + t * (to[i] - from[i]);
    }
}

}
