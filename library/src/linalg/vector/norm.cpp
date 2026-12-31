#include "linalg/vector/norm.hpp"

#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"

#include <cmath>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kGroup = 4;

Real largest_of(std::span<const Real, kGroup> group) noexcept
{
    const Real front = larger(std::abs(group[0]), std::abs(group[1]));
    const Real back = larger(std::abs(group[2]), std::abs(group[3]));
    return larger(front, back);
}

}

Real infinity_norm(std::span<const Real> values) noexcept
{
    Real norm = 0.0;
    while (values.size() >= kGroup)
    {
        norm = larger(norm, largest_of(values.first<kGroup>()));
        values = values.subspan(kGroup);
    }
    for (const Real value : values)
    {
        norm = larger(norm, std::abs(value));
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
