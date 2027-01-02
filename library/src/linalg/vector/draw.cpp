#include "linalg/vector/draw.hpp"

#include "core/numbers.hpp"

#include <random>
#include <span>

namespace biyos::linalg
{

Real drawn(std::mt19937_64 &draws) noexcept
{
    constexpr int kSpare = 11;
    return static_cast<Real>(draws() >> kSpare) * 0x1p-53;
}

void draw(std::mt19937_64 &draws, std::span<Real> values, Real largest) noexcept
{
    for (Real &value : values)
    {
        value = largest * (2.0 * drawn(draws) - 1.0);
    }
}

}
