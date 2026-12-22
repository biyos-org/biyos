#include "linalg/vector/norm.hpp"

#include "core/numbers.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace biyos::linalg
{

Real infinity_norm(std::span<const Real> values) noexcept
{
    Real norm = 0.0;
    for (const Real value : values)
    {
        const Real size = std::abs(value);
        if (std::isnan(size))
        {
            return size;
        }
        norm = (std::max)(norm, size);
    }
    return norm;
}

Real one_norm(std::span<const Real> values) noexcept
{
    Real norm = 0.0;
    for (const Real value : values)
    {
        norm += std::abs(value);
    }
    return norm;
}

Real two_norm(std::span<const Real> values) noexcept
{
    Real norm = 0.0;
    for (const Real value : values)
    {
        if (std::isnan(value))
        {
            return value;
        }
        norm = std::hypot(norm, value);
    }
    return norm;
}

}
