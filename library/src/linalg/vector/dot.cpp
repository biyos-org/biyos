#include "linalg/vector/dot.hpp"

#include "core/numbers.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kSums = 4;

}

Real dot(std::span<const Real> x, std::span<const Real> y) noexcept
{
    std::array<Real, kSums> sums{};
    std::size_t i = 0;
    for (; i + kSums <= x.size(); i += kSums)
    {
        for (std::size_t k = 0; k < kSums; ++k)
        {
            sums[k] += x[i + k] * y[i + k];
        }
    }
    Real sum = (sums[0] + sums[1]) + (sums[2] + sums[3]);
    for (; i < x.size(); ++i)
    {
        sum += x[i] * y[i];
    }
    return sum;
}

}
